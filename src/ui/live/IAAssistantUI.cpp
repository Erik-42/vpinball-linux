// license:GPLv3+

#include "core/stdafx.h"
#include "IAAssistantUI.h"

#include "core/I18n.h"
#include "core/player.h"
#include "ui/live/IconsLucide.h"
#include "ui/live/ImGuiHelpers.h"
#include "ui/live/LiveUI.h"
#include "ui/live/EditorUI.h"
#include "ui/live/editor/Selection.h"
#include "ui/live/editor/parts/EditorUIPart.h"
#include "imgui/imgui_stdlib.h"

#include "plugins/iaassistant/common.h"

#include <chrono>
#include <ctime>
#include <sstream>

using VPX::I18n::Tr;
using VPX::I18n::TrIcon;

namespace
{

   string NowStamp()
   {
      const std::time_t now = std::time(nullptr);
      std::tm local {};
#ifdef _WIN32
      localtime_s(&local, &now);
#else
      localtime_r(&now, &local);
#endif
      char buffer[8];
      if (std::strftime(buffer, sizeof(buffer), "%H:%M", &local) == 0)
         return {};
      return buffer;
   }

} // namespace

IAAssistantUI::IAAssistantUI(LiveUI &liveUI)
   : m_liveUI(liveUI)
{
}

IAAssistantUI::~IAAssistantUI()
{
   m_alive = false;
   for (int i = 0; i < 100 && m_busy.load(); ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

void IAAssistantUI::Open(const string &initialContext, const string &seedPrompt)
{
   m_isOpened = true;
   if (!initialContext.empty())
      m_context = initialContext;
   if (m_chat.empty())
      m_chat.push_back({ ChatLine::Role::System, Tr("VPX assistant: analyse the table, suggest changes or write VBScript, then apply a reply to the runtime with Run script."), {} });
   if (!seedPrompt.empty())
   {
      m_input = seedPrompt;
      SendCurrentPrompt();
   }
}

void IAAssistantUI::Close() { m_isOpened = false; }

void IAAssistantUI::SetContext(const string &context) { m_context = context; }

void IAAssistantUI::AppendContext(const string &chunk)
{
   if (chunk.empty())
      return;
   if (!m_context.empty())
      m_context += "\n\n";
   m_context += chunk;
}

string IAAssistantUI::BuildTableContext() const
{
   if (g_pplayer == nullptr || g_pplayer->m_ptable == nullptr)
      return {};
   const string path = PathToUTF8(g_pplayer->m_ptable->m_filename);
   iaassistant::TableAnalysis analysis = iaassistant::analyze_table_path(path);
   if (analysis.elements.empty())
   {
      // Folder pack: play path may be the .vpz zip inside a directory that has table.json
      const std::filesystem::path parent = g_pplayer->m_ptable->m_filename.parent_path();
      analysis = iaassistant::analyze_table_path(PathToUTF8(parent));
   }
   std::ostringstream out;
   out << "Table: " << path << "\nparts: " << analysis.elements.size() << '\n';
   size_t n = 0;
   for (const auto &el : analysis.elements)
   {
      out << "- " << el.name << " type=" << static_cast<int>(el.type) << " @(" << el.x << ',' << el.y << ")\n";
      if (++n >= 40)
         break;
   }
   return out.str();
}

string IAAssistantUI::BuildSelectionContext() const
{
   if (!m_liveUI.IsEditorUIOpened())
      return "No live editor selection (editor closed).\n";
   const auto &editor = m_liveUI.m_editorUI;
   std::ostringstream out;
   out << "Editor selection:\n";
   if (editor.m_selection.GetType() != VPX::EditorUI::Selection::S_EDITABLE || editor.m_multiSel.empty())
   {
      out << "(none)\n";
      return out.str();
   }
   for (const auto &uiPart : editor.m_multiSel)
   {
      IEditable *const part = uiPart ? uiPart->GetEditable() : nullptr;
      if (part == nullptr)
         continue;
      out << "- " << part->GetName() << " type=" << static_cast<int>(part->GetItemType()) << '\n';
   }
   return out.str();
}

void IAAssistantUI::InjectTableContext()
{
   AppendContext(BuildTableContext());
   m_liveUI.PushNotification(Tr("AI: table context attached"), 2500);
}

void IAAssistantUI::InjectSelectionContext()
{
   AppendContext(BuildSelectionContext());
   m_liveUI.PushNotification(Tr("AI: selection attached"), 2500);
}

void IAAssistantUI::RequestAnalyzeTable()
{
   Open();
   InjectTableContext();
   m_input = Tr("Analyse this Visual Pinball table (max 6 concrete bullets).");
   SendCurrentPrompt();
}

void IAAssistantUI::RequestSuggestTable()
{
   Open();
   InjectTableContext();
   m_input = Tr("Suggest 5 concrete gameplay and layout improvements (no questions).");
   SendCurrentPrompt();
}

void IAAssistantUI::DrainPendingReplies()
{
   std::vector<ChatLine> pending;
   {
      std::lock_guard<std::mutex> lock(m_pendingMutex);
      pending.swap(m_pending);
   }
   if (pending.empty())
      return;
   for (auto &line : pending)
      m_chat.push_back(std::move(line));
   m_scrollToBottom = true;
}

void IAAssistantUI::SendCurrentPrompt()
{
   if (m_busy.load())
   {
      m_liveUI.PushNotification(Tr("AI: request already running…"), 2500);
      return;
   }
   string prompt = m_input;
   // trim
   while (!prompt.empty() && (prompt.back() == ' ' || prompt.back() == '\n' || prompt.back() == '\r'))
      prompt.pop_back();
   if (prompt.empty())
      return;

   m_chat.push_back({ ChatLine::Role::User, prompt, NowStamp() });
   m_input.clear();
   m_scrollToBottom = true;

   string full = prompt;
   if (!m_context.empty())
      full = "Contexte:\n" + m_context + "\n\nQuestion:\n" + prompt;

   m_busy = true;

   std::thread([this, full]() {
      iaassistant::Config cfg = iaassistant::Config::load(iaassistant::Config::default_config_path());
      if (cfg.api_provider.empty())
         cfg.api_provider = "local";
      if (cfg.timeout_seconds < 60)
         cfg.timeout_seconds = 180;
      if (cfg.max_tokens > 128)
         cfg.max_tokens = 96;
      auto client = iaassistant::create_client(cfg);
      iaassistant::AIResult result = client->call(full);

      ChatLine line;
      if (!result.success)
      {
         line.role = ChatLine::Role::Error;
         line.text = result.error_message.empty() ? Tr("AI: the request failed") : result.error_message;
      }
      else
      {
         line.role = ChatLine::Role::Assistant;
         line.text = result.response;
      }
      line.when = NowStamp();

      if (m_alive.load())
      {
         std::lock_guard<std::mutex> lock(m_pendingMutex);
         m_pending.push_back(std::move(line));
      }
      m_busy = false;
   }).detach();
}

void IAAssistantUI::RunLastReplyAsScript()
{
   string script;
   for (auto it = m_chat.rbegin(); it != m_chat.rend(); ++it)
   {
      if (it->role == ChatLine::Role::Assistant)
      {
         script = it->text;
         break;
      }
   }
   if (script.empty())
   {
      m_liveUI.PushNotification(Tr("AI: no reply to run"), 3000);
      return;
   }
   // Strip markdown fences if present
   if (script.find("```") != string::npos)
   {
      const size_t a = script.find("```");
      size_t start = script.find('\n', a);
      if (start == string::npos)
         start = a + 3;
      else
         ++start;
      const size_t b = script.find("```", start);
      if (b != string::npos)
         script = script.substr(start, b - start);
   }
   if (g_pplayer == nullptr || g_pplayer->m_scriptInterpreter == nullptr)
   {
      m_liveUI.PushNotification(Tr("AI: no script interpreter (start the table in Play first)"), 5000);
      return;
   }
   g_pplayer->m_scriptInterpreter->Evaluate(script, true);
   m_liveUI.PushNotification(Tr("AI: script executed"), 3000);
   if (m_liveUI.IsDebuggerOpened())
      m_liveUI.m_debuggerUI.AddLog("[IA] script executed (" + std::to_string(script.size()) + " chars)");
}

void IAAssistantUI::CopyLastAssistantReply() const
{
   string text;
   for (auto it = m_chat.rbegin(); it != m_chat.rend(); ++it)
   {
      if (it->role == ChatLine::Role::Assistant)
      {
         text = it->text;
         break;
      }
   }
   if (text.empty())
      text = m_context;
   if (text.empty())
      return;
   ImGui::SetClipboardText(text.c_str());
   m_liveUI.PushNotification(Tr("AI: reply copied"), 2000);
}

bool IAAssistantUI::AtBottom() const
{
   return ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.f;
}

void IAAssistantUI::RenderToolbar()
{
   const float dpi = m_liveUI.GetDPI();

   if (IconButtonInk(ICON_LC_LAYERS, "##IACtxTable"))
      InjectTableContext();
   if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", Tr("Attach the table context"));
   ImGui::SameLine();
   if (IconButtonInk(ICON_LC_MOUSE_POINTER_2, "##IACtxSel"))
      InjectSelectionContext();
   if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", Tr("Attach the editor selection"));
   ImGui::SameLine();
   ImGui::BeginDisabled(m_busy.load());
   if (IconButtonInk(ICON_LC_SEARCH, "##IAAnalyze"))
      RequestAnalyzeTable();
   if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", Tr("Analyse the table"));
   ImGui::SameLine();
   if (IconButtonInk(ICON_LC_LIGHTBULB, "##IASuggest"))
      RequestSuggestTable();
   if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", Tr("Improvement Suggestions"));
   ImGui::EndDisabled();
   ImGui::SameLine();
   if (IconButtonInk(ICON_LC_COPY, "##IACopy"))
      CopyLastAssistantReply();
   if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", Tr("Copy the last reply (or the attached context)"));
   ImGui::SameLine();
   if (IconButtonInk(ICON_LC_CODE, "##IARunScript"))
      RunLastReplyAsScript();
   if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", Tr("Run the last reply as a table script"));
   ImGui::SameLine();
   if (IconButtonInk(ICON_LC_TRASH_2, "##IAClear"))
   {
      m_chat.clear();
      m_context.clear();
      m_scrollToBottom = true;
   }
   if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", Tr("Clear the chat and the attached context"));

   if (!m_context.empty())
   {
      ImGui::Separator();
      ImGui::TextDisabled(Tr("Attached context (%zu chars)"), m_context.size());
      if (ImGui::BeginChild("##IAContext", ImVec2(0.f, 64.f * dpi), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar))
         ImGui::TextUnformatted(m_context.c_str());
      ImGui::EndChild();
   }
}

void IAAssistantUI::RenderChatLine(const ChatLine &line, const int id, const float dpi)
{
   const char *author = nullptr;
   ImVec4 authorColor;
   ImU32 background;
   switch (line.role)
   {
   case ChatLine::Role::User:
      author = Tr("You");
      authorColor = ImVec4(0.55f, 0.78f, 1.f, 1.f);
      background = ImGui::GetColorU32(ImVec4(0.16f, 0.30f, 0.44f, 1.f));
      break;
   case ChatLine::Role::Assistant:
      author = Tr("Assistant");
      authorColor = ImVec4(0.60f, 0.85f, 0.64f, 1.f);
      background = ImGui::GetColorU32(ImVec4(0.19f, 0.23f, 0.19f, 1.f));
      break;
   case ChatLine::Role::Error:
      author = Tr("Error");
      authorColor = ImVec4(1.f, 0.55f, 0.5f, 1.f);
      background = ImGui::GetColorU32(ImVec4(0.30f, 0.15f, 0.15f, 1.f));
      break;
   default:
      author = Tr("System");
      authorColor = ImVec4(0.66f, 0.70f, 0.74f, 1.f);
      background = ImGui::GetColorU32(ImVec4(0.17f, 0.17f, 0.19f, 1.f));
      break;
   }

   // The user writes on the right, the assistant answers on the left
   const bool right = line.role == ChatLine::Role::User;
   const float pad = 8.f * dpi;
   const float avail = ImGui::GetContentRegionAvail().x;
   const float maxBubble = std::max(160.f * dpi, avail * 0.82f);
   const float wrap = maxBubble - 2.f * pad;

   const string header = line.when.empty() ? string(author) : string(author) + "  " + line.when;
   const float headerWidth = ImGui::CalcTextSize(header.c_str()).x;
   if (right)
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, avail - headerWidth));
   ImGui::TextColored(authorColor, "%s", header.c_str());

   // Width from the text, so short messages keep a small bubble; the height
   // follows the wrapped text through the auto-resizing child.
   const ImVec2 natural = ImGui::CalcTextSize(line.text.c_str(), nullptr, false, wrap);
   const float bubbleWidth = std::min(maxBubble, std::max(96.f * dpi, natural.x + 2.f * pad + 8.f * dpi));
   if (right)
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, avail - bubbleWidth));

   ImGui::PushID(id);
   ImGui::PushStyleColor(ImGuiCol_ChildBg, background);
   ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 9.f * dpi);
   ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
   if (ImGui::BeginChild("##bubble", ImVec2(bubbleWidth, 0.f), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar))
   {
      ImGui::PushTextWrapPos(0.f);
      ImGui::TextUnformatted(line.text.c_str());
      ImGui::PopTextWrapPos();
   }
   ImGui::EndChild();
   ImGui::PopStyleVar(2);
   ImGui::PopStyleColor();
   ImGui::PopID();
   ImGui::Dummy(ImVec2(0.f, 2.f * dpi));
}

void IAAssistantUI::RenderComposer(const float dpi)
{
   const ImGuiStyle &style = ImGui::GetStyle();

   // Keep the caret in the field between two messages, as in the chat of a desktop application
   if (m_focusInput && !m_busy.load())
   {
      ImGui::SetKeyboardFocusHere();
      m_focusInput = false;
   }

   ImGui::BeginDisabled(m_busy.load());
   ImGui::SetNextItemWidth(-1.f);
   const ImVec2 inputPos = ImGui::GetCursorScreenPos();
   const float inputHeight = ImGui::GetTextLineHeight() * 2.6f + 2.f * style.FramePadding.y;
   const bool submitted = ImGui::InputTextMultiline("##IAInput", &m_input, ImVec2(-1.f, inputHeight), ImGuiInputTextFlags_CtrlEnterForNewLine);
   if (m_input.empty() && !ImGui::IsItemActive())
      ImGui::GetWindowDrawList()->AddText(ImVec2(inputPos.x + style.FramePadding.x + 2.f, inputPos.y + style.FramePadding.y),
         ImGui::GetColorU32(ImGuiCol_TextDisabled), Tr("Message the assistant…"));

   const bool clicked = ImGui::Button(TrIcon(ICON_LC_ARROW_UP, "Send").c_str());
   ImGui::SameLine();
   ImGui::TextDisabled("%s", Tr("Enter sends, Shift+Enter starts a new line"));
   ImGui::EndDisabled();

   if ((submitted || clicked) && !m_busy.load())
   {
      SendCurrentPrompt();
      m_focusInput = true;
   }
}

void IAAssistantUI::Update()
{
   if (!m_isOpened)
      return;

   DrainPendingReplies();

   const float dpi = m_liveUI.GetDPI();
   // Default dock: right edge of the playfield, never over the centre.
   const ImGuiViewport *const viewport = ImGui::GetMainViewport();
   const float panelWidth = std::min(560.f * dpi, viewport->WorkSize.x * 0.32f);
   const float panelHeight = std::min(720.f * dpi, viewport->WorkSize.y * 0.8f);
   ImGui::SetNextWindowPos(
      ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - panelWidth - 16.f * dpi, viewport->WorkPos.y + 16.f * dpi),
      ImGuiCond_FirstUseEver);
   ImGui::SetNextWindowSize(ImVec2(panelWidth, panelHeight), ImGuiCond_FirstUseEver);
   bool open = true;
   const string title = TrIcon(ICON_LC_ATOM, "AI Assistant") + "###iaassistant";
   if (ImGui::Begin(title.c_str(), &open))
   {
      RenderToolbar();
      ImGui::Separator();

      // Messages, in a scrolling area that leaves room for the composer
      const float composerHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetTextLineHeightWithSpacing()
         + ImGui::GetTextLineHeight() * 2.6f + 2.f * ImGui::GetStyle().FramePadding.y + 4.f * dpi;
      if (ImGui::BeginChild("##IAChat", ImVec2(0.f, -composerHeight), ImGuiChildFlags_Borders))
      {
         for (size_t i = 0; i < m_chat.size(); ++i)
            RenderChatLine(m_chat[i], static_cast<int>(i), dpi);
         if (m_busy.load())
            ImGui::TextDisabled("%s  %s", ICON_LC_TIMER, Tr("The assistant is writing…"));
         if (m_scrollToBottom || AtBottom())
         {
            ImGui::SetScrollHereY(1.f);
            m_scrollToBottom = false;
         }
      }
      ImGui::EndChild();

      RenderComposer(dpi);
   }
   ImGui::End();
   if (!open)
      Close();
}
