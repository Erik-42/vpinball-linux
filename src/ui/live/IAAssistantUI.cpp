// license:GPLv3+

#include "core/stdafx.h"
#include "IAAssistantUI.h"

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
#include <sstream>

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
      m_chat.push_back({ ChatLine::Role::System,
         "Assistant VPX : analyse la table, propose des changements, ou génère du VBScript. "
         "Utilise « Exécuter le script » pour appliquer une réponse VBS au runtime." });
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
   m_liveUI.PushNotification("IA: contexte table attaché", 2500);
}

void IAAssistantUI::InjectSelectionContext()
{
   AppendContext(BuildSelectionContext());
   m_liveUI.PushNotification("IA: sélection attachée", 2500);
}

void IAAssistantUI::RequestAnalyzeTable()
{
   Open();
   InjectTableContext();
   m_input = "Analyse cette table Visual Pinball en français (max 6 puces concrètes).";
   SendCurrentPrompt();
}

void IAAssistantUI::RequestSuggestTable()
{
   Open();
   InjectTableContext();
   m_input = "Propose 5 améliorations concrètes pour le gameplay/layout (français, pas de questions).";
   SendCurrentPrompt();
}

void IAAssistantUI::DrainPendingReplies()
{
   std::vector<ChatLine> pending;
   {
      std::lock_guard<std::mutex> lock(m_pendingMutex);
      pending.swap(m_pending);
   }
   for (auto &line : pending)
      m_chat.push_back(std::move(line));
}

void IAAssistantUI::SendCurrentPrompt()
{
   if (m_busy.load())
   {
      m_liveUI.PushNotification("IA: requête déjà en cours…", 2500);
      return;
   }
   string prompt = m_input;
   // trim
   while (!prompt.empty() && (prompt.back() == ' ' || prompt.back() == '\n' || prompt.back() == '\r'))
      prompt.pop_back();
   if (prompt.empty())
      return;

   m_chat.push_back({ ChatLine::Role::User, prompt });
   m_input.clear();

   string full = prompt;
   if (!m_context.empty())
      full = "Contexte:\n" + m_context + "\n\nQuestion:\n" + prompt;

   m_busy = true;
   m_chat.push_back({ ChatLine::Role::System, "… génération en cours (Ollama peut prendre 1–3 min) …" });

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
         line.text = result.error_message.empty() ? "Échec IA" : result.error_message;
      }
      else
      {
         line.role = ChatLine::Role::Assistant;
         line.text = result.response;
      }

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
      m_liveUI.PushNotification("IA: aucune réponse à exécuter", 3000);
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
      m_liveUI.PushNotification("IA: interpréteur script indisponible (lance la table en Play)", 5000);
      return;
   }
   g_pplayer->m_scriptInterpreter->Evaluate(script, true);
   m_liveUI.PushNotification("IA: script exécuté", 3000);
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
   m_liveUI.PushNotification("IA: réponse copiée", 2000);
}

void IAAssistantUI::Update()
{
   if (!m_isOpened)
      return;

   DrainPendingReplies();
   // Drop the transient "generating…" line once a real reply arrives
   if (!m_busy.load() && !m_chat.empty() && m_chat.back().role == ChatLine::Role::System
      && m_chat.back().text.find("génération") != string::npos)
   {
      // keep until pending drained in same frame — remove if last non-pending is still the spinner after drain
      if (m_chat.size() >= 2 && (m_chat[m_chat.size() - 2].role == ChatLine::Role::Assistant || m_chat[m_chat.size() - 2].role == ChatLine::Role::Error
                                  || m_chat.back().role == ChatLine::Role::System))
      {
         // If we appended assistant after spinner, erase spinner
         for (size_t i = 0; i + 1 < m_chat.size(); ++i)
         {
            if (m_chat[i].role == ChatLine::Role::System && m_chat[i].text.find("génération") != string::npos
               && (m_chat[i + 1].role == ChatLine::Role::Assistant || m_chat[i + 1].role == ChatLine::Role::Error))
            {
               m_chat.erase(m_chat.begin() + static_cast<std::ptrdiff_t>(i));
               break;
            }
         }
      }
   }

   const float dpi = m_liveUI.GetDPI();
   // Default dock: right edge of the playfield, never over the centre.
   const ImGuiViewport* const viewport = ImGui::GetMainViewport();
   const float panelWidth = std::min(560.f * dpi, viewport->WorkSize.x * 0.32f);
   const float panelHeight = std::min(720.f * dpi, viewport->WorkSize.y * 0.8f);
   ImGui::SetNextWindowPos(
      ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - panelWidth - 16.f * dpi, viewport->WorkPos.y + 16.f * dpi),
      ImGuiCond_FirstUseEver);
   ImGui::SetNextWindowSize(ImVec2(panelWidth, panelHeight), ImGuiCond_FirstUseEver);
   bool open = true;
   if (ImGui::Begin(ICON_LC_ATOM " IA Assistant", &open))
   {
      if (IconButtonInk(ICON_LC_LAYERS, "##IACtxTable"))
         InjectTableContext();
      if (ImGui::IsItemHovered())
         ImGui::SetTooltip("Attacher le contexte table");
      ImGui::SameLine();
      if (IconButtonInk(ICON_LC_MOUSE_POINTER_2, "##IACtxSel"))
         InjectSelectionContext();
      if (ImGui::IsItemHovered())
         ImGui::SetTooltip("Attacher la sélection éditeur");
      ImGui::SameLine();
      ImGui::BeginDisabled(m_busy.load());
      if (IconButtonInk(ICON_LC_SEARCH, "##IAAnalyze"))
         RequestAnalyzeTable();
      if (ImGui::IsItemHovered())
         ImGui::SetTooltip("Analyser la table");
      ImGui::SameLine();
      if (IconButtonInk(ICON_LC_LIGHTBULB, "##IASuggest"))
         RequestSuggestTable();
      if (ImGui::IsItemHovered())
         ImGui::SetTooltip("Suggestions d'amélioration");
      ImGui::EndDisabled();
      ImGui::SameLine();
      if (IconButtonInk(ICON_LC_COPY, "##IACopy"))
         CopyLastAssistantReply();
      if (ImGui::IsItemHovered())
         ImGui::SetTooltip("Copier la dernière réponse (ou le contexte)");
      ImGui::SameLine();
      if (IconButtonInk(ICON_LC_CODE, "##IARunScript"))
         RunLastReplyAsScript();
      if (ImGui::IsItemHovered())
         ImGui::SetTooltip("Exécuter la dernière réponse comme VBScript");
      ImGui::SameLine();
      if (IconButtonInk(ICON_LC_TRASH_2, "##IAClear"))
      {
         m_chat.clear();
         m_context.clear();
      }
      if (ImGui::IsItemHovered())
         ImGui::SetTooltip("Effacer chat + contexte");

      if (!m_context.empty())
      {
         ImGui::Separator();
         ImGui::TextDisabled("Contexte attaché (%zu car.)", m_context.size());
         if (ImGui::BeginChild("##IAContext", ImVec2(0.f, 72.f * dpi), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar))
            ImGui::TextUnformatted(m_context.c_str());
         ImGui::EndChild();
      }

      ImGui::Separator();
      if (ImGui::BeginChild("##IAChat", ImVec2(0.f, -ImGui::GetFrameHeightWithSpacing() * 2.2f), ImGuiChildFlags_Borders))
      {
         for (const auto &line : m_chat)
         {
            ImVec4 color = ImGui::GetStyleColorVec4(ImGuiCol_Text);
            const char *prefix = "";
            switch (line.role)
            {
            case ChatLine::Role::System:
               color = ImVec4(0.65f, 0.7f, 0.75f, 1.f);
               prefix = "[sys] ";
               break;
            case ChatLine::Role::User:
               color = ImVec4(0.55f, 0.85f, 1.f, 1.f);
               prefix = "Vous: ";
               break;
            case ChatLine::Role::Assistant:
               color = ImVec4(0.7f, 1.f, 0.7f, 1.f);
               prefix = "IA: ";
               break;
            case ChatLine::Role::Error:
               color = ImVec4(1.f, 0.45f, 0.4f, 1.f);
               prefix = "Erreur: ";
               break;
            }
            ImGui::PushStyleColor(ImGuiCol_Text, color);
            ImGui::TextWrapped("%s%s", prefix, line.text.c_str());
            ImGui::PopStyleColor();
         }
         if (m_busy.load())
            ImGui::TextDisabled("…");
         ImGui::SetScrollHereY(1.f);
      }
      ImGui::EndChild();

      ImGui::BeginDisabled(m_busy.load());
      ImGui::SetNextItemWidth(-1.f);
      const bool submit = ImGui::InputTextWithHint("##IAInput", "Message à l'IA (Entrée pour envoyer)", &m_input, ImGuiInputTextFlags_EnterReturnsTrue);
      if (ImGui::Button(ICON_LC_ZAP " Envoyer") || submit)
      {
         SendCurrentPrompt();
         ImGui::SetKeyboardFocusHere(-1);
      }
      ImGui::EndDisabled();
   }
   ImGui::End();
   if (!open)
      Close();
}
