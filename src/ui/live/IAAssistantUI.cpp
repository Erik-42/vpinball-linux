// license:GPLv3+

#include "core/stdafx.h"
#include "IAAssistantUI.h"

#include "core/I18n.h"
#include "core/Settings.h"
#include "core/player.h"
#include "parts/pintable.h"
#include "utils/JSONSerializer.h"
#include "ui/live/IconsLucide.h"
#include "ui/live/ImGuiHelpers.h"
#include "ui/live/LiveUI.h"
#include "ui/live/EditorUI.h"
#include "ui/live/editor/Selection.h"
#include "ui/live/editor/parts/EditorUIPart.h"
#include "imgui/imgui_stdlib.h"

#include "plugins/iaassistant/common.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <ctime>
#include <sstream>

using VPX::I18n::Tr;
using VPX::I18n::TrIcon;
using VPX::EditorUI::EditorUI;
using VPX::EditorUI::Selection;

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

   // Short human duration for the pending bubble and the reply header ("1,4 s", "12 s", "2 min 5 s").
   string FormatSeconds(const double seconds)
   {
      char buffer[32];
      if (seconds < 10.)
         snprintf(buffer, sizeof(buffer), "%.1f s", seconds);
      else if (seconds < 60.)
         snprintf(buffer, sizeof(buffer), "%d s", static_cast<int>(seconds));
      else
         snprintf(buffer, sizeof(buffer), "%d min %02d s", static_cast<int>(seconds) / 60, static_cast<int>(seconds) % 60);
      string text(buffer);
      std::ranges::replace(text, '.', ','); // French decimal separator, as the rest of the UI
      return text;
   }

   // Instruction sent with every request so the model knows how to modify the table. Kept in
   // English: it is read by the model, not by the user, and stays short to leave room for the
   // context (models with a small window are the common case).
   const char *ActionProtocol()
   {
      return "You are the assistant of Visual Pinball X (VPX). To modify the open table, answer with a\n"
             "short text and one fenced json block holding an array of actions:\n"
             "```json\n"
             "{\"actions\":[\n"
             "  {\"action\":\"set_table_info\",\"fields\":{\"name\":\"…\",\"author\":\"…\",\"version\":\"…\",\"release_date\":\"…\",\"email\":\"…\","
             "\"website\":\"…\",\"blurb\":\"…\",\"description\":\"…\",\"rules\":\"…\"}},\n"
             "  {\"action\":\"set_script\",\"code\":\"' VBScript source of the whole table\"},\n"
             "  {\"action\":\"add_part\",\"type\":\"bumper\",\"name\":\"Bumper1\",\"x\":320,\"y\":640},\n"
             "  {\"action\":\"move_part\",\"name\":\"Bumper1\",\"x\":340,\"y\":660},\n"
             "  {\"action\":\"rename_part\",\"name\":\"Bumper1\",\"new_name\":\"Bumper2\"},\n"
             "  {\"action\":\"delete_part\",\"name\":\"Bumper1\"},\n"
             "  {\"action\":\"set_table_setting\",\"group\":\"Physics\",\"prop\":\"Gravity\",\"value\":9.8}\n"
             "]}\n"
             "```\n"
             "Part types: bumper, light, trigger, surface, flipper, plunger, ball, spinner, timer, kicker,\n"
             "target, decal, textbox, ramp, gate, rubber, primitive, flasher, lightseq, dispreel.\n"
             "Coordinates are VPX units (the playfield is about 0..1000 x 0..2000). Only use the actions\n"
             "needed for the request, keep the existing script unless asked to rewrite it, and never\n"
             "add prose inside the json block.";
   }

   // JSON object/array starting at `start`, matched by counting braces (strings aware).
   bool ExtractJsonBlock(const string &text, const size_t start, string &out)
   {
      int depth = 0;
      bool inString = false, escape = false;
      for (size_t i = start; i < text.size(); ++i)
      {
         const char c = text[i];
         if (inString)
         {
            if (escape)
               escape = false;
            else if (c == '\\')
               escape = true;
            else if (c == '"')
               inString = false;
            continue;
         }
         if (c == '"')
            inString = true;
         else if (c == '{' || c == '[')
            depth++;
         else if (c == '}' || c == ']')
         {
            if (--depth == 0)
            {
               out = text.substr(start, i - start + 1);
               return true;
            }
         }
      }
      return false;
   }

   // Last JSON block of a reply that carries an action, fenced or not. A block with an
   // "actions" array wins over a single action object, wherever they sit in the reply.
   bool FindActionJson(const string &reply, nlohmann::json &actions)
   {
      nlohmann::json fallback;
      bool hasFallback = false;
      const auto consider = [&](nlohmann::json &&parsed) -> bool
      {
         if (!parsed.is_object())
            return false;
         if (parsed.contains("actions") && parsed["actions"].is_array())
         {
            actions = std::move(parsed);
            return true;
         }
         if (!hasFallback && parsed.contains("action"))
         {
            fallback = std::move(parsed);
            hasFallback = true;
         }
         return false;
      };

      const auto tryAt = [&](const size_t start) -> bool
      {
         string block;
         if (!ExtractJsonBlock(reply, start, block))
            return false;
         try
         {
            return consider(nlohmann::json::parse(block));
         }
         catch (const std::exception &)
         {
            return false;
         }
      };

      // Fenced blocks first: the protocol asks for one, and they may hold leading prose
      size_t fence = reply.rfind("```");
      while (fence != string::npos)
      {
         const size_t bodyStart = reply.find('\n', fence);
         const size_t bodyEnd = bodyStart == string::npos ? string::npos : reply.find("```", bodyStart);
         if (bodyStart != string::npos)
         {
            const size_t open = reply.find_first_of("[{", bodyStart);
            if (open != string::npos && (bodyEnd == string::npos || open < bodyEnd) && tryAt(open))
               return true;
         }
         fence = fence == 0 ? string::npos : reply.rfind("```", fence - 1);
      }

      // Bare JSON: every opening brace, newest first
      for (size_t pos = reply.rfind('{'); pos != string::npos; pos = pos == 0 ? string::npos : reply.rfind('{', pos - 1))
         if (tryAt(pos))
            return true;

      if (hasFallback)
      {
         actions = std::move(fallback);
         return true;
      }
      return false;
   }

   // Item type of an action type name ("bumper", "light"…), using the engine's own names
   ItemTypeEnum PartTypeFromName(const string &name)
   {
      string lower = name;
      std::ranges::transform(lower, lower.begin(), [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
      if (lower == "wall")
         lower = "surface";
      else if (lower == "target")
         lower = "hittarget";
      else if (lower == "text")
         lower = "textbox";
      const int type = JSONSerializer::GetPartTypeFromName(lower);
      return type < 0 ? eItemInvalid : static_cast<ItemTypeEnum>(type);
   }

   const char *PartTypeName(const ItemTypeEnum type)
   {
      const char *const name = JSONSerializer::GetPartTypeName(static_cast<int>(type));
      return name != nullptr ? name : "unknown";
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
      m_chat.push_back({ ChatLine::Role::System,
         Tr("VPX assistant: analyse the table, rewrite its script or its description, add and move parts, then apply the reply to the table with Apply (or run it in game with Run script)."), {} });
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
   PinTable *const table = g_pplayer != nullptr ? g_pplayer->m_ptable : nullptr;
   if (table == nullptr)
      return {};

   const auto line = [](std::ostringstream &out, const char *label, const string &value)
   {
      if (!value.empty())
         out << label << ": " << value << '\n';
   };

   std::ostringstream out;
   out << "Table file: " << PathToUTF8(table->m_filename) << '\n';
   line(out, "Name", table->m_tableName);
   line(out, "Author", table->m_author);
   line(out, "Version", table->m_version);
   line(out, "Release date", table->m_releaseDate);
   line(out, "Email", table->m_authorEMail);
   line(out, "Website", table->m_webSite);
   line(out, "Blurb", table->m_blurb);
   line(out, "Description", table->m_description);
   line(out, "Rules", table->m_rules);
   if (table->m_script_protected)
      out << "Script: protected, not readable\n";

   // Parts: script name, type and position, everything the editor can move or delete
   const vector<IEditable *> &parts = table->GetParts();
   out << "Parts (" << parts.size() << "):\n";
   size_t listed = 0;
   for (const IEditable *const part : parts)
   {
      const string name = part->GetName();
      if (name.empty())
         continue;
      const Vertex2D center = part->GetCenter();
      out << "- " << name << " type=" << PartTypeName(part->GetItemType()) << " x=" << static_cast<int>(center.x)
          << " y=" << static_cast<int>(center.y) << '\n';
      if (++listed >= 400)
      {
         out << "… (" << parts.size() - listed << " more parts)\n";
         break;
      }
   }

   // Collections, as the model needs them to wire a new part to a collection
   const auto &collections = table->GetCollections();
   if (!collections.empty())
   {
      out << "Collections (" << collections.size() << "):\n";
      for (const Collection *const collection : collections)
         out << "- " << collection->m_name << " (" << collection->GetParts().size() << " parts)\n";
   }

   // Script: enough to code without flooding the smallest model windows
   constexpr size_t maxScript = 12000;
   if (!table->m_script_text.empty() && !table->m_script_protected)
   {
      out << "Script (" << table->m_script_text.size() << " bytes):\n";
      if (table->m_script_text.size() > maxScript)
         out << table->m_script_text.substr(0, maxScript) << "\n… (script truncated)\n";
      else
         out << table->m_script_text << '\n';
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
   // The first message attaches the table on its own: appending it a second time doubled the
   // payload sent to the model (and ate its window for nothing)
   if (m_context.find("Table file: ") != string::npos)
   {
      m_liveUI.PushNotification(Tr("AI: table context already attached"), 2500);
      return;
   }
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
   m_requestPending = false;
   for (auto &line : pending)
   {
      // The panel may be scrolled up (or hidden behind the playfield): an error has to be
      // visible without looking for the red bubble, and a reply that landed while the chat was
      // closed announces itself instead of waiting to be found.
      if (line.role == ChatLine::Role::Error)
         m_liveUI.PushNotification(string(Tr("AI: ")) + line.text.substr(0, 200), 6000);
      else if (line.role == ChatLine::Role::Assistant && !m_isOpened)
         m_liveUI.PushNotification(Tr("AI: the reply is ready"), 4000);
      m_chat.push_back(std::move(line));
   }
   m_scrollToBottom = true;
}

void IAAssistantUI::AttachTableContextIfMissing()
{
   if (!m_context.empty())
      return;
   string context = BuildTableContext();
   if (context.empty())
      return; // no table open: nothing to describe
   m_context = std::move(context);
   const size_t chars = m_context.size();
   const size_t lines = std::ranges::count(m_context, '\n');
   char buffer[256];
   snprintf(buffer, sizeof(buffer), Tr("Table context attached automatically (%zu characters, %zu lines): the assistant sees the metadata, the parts and the script."), chars,
      lines);
   m_chat.push_back({ ChatLine::Role::System, buffer, NowStamp(), Tr("automatic") });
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

   // Without a context the model answers that it cannot see the table: attach it on the first
   // message instead of waiting for the layers button.
   AttachTableContextIfMissing();

   m_chat.push_back({ ChatLine::Role::User, prompt, NowStamp(), {} });
   m_input.clear();
   m_scrollToBottom = true;

   string full = ActionProtocol();
   full += "\n\n---\n\n";
   if (!m_context.empty())
      full += "Context:\n" + m_context + "\n\n";
   full += "Request:\n" + prompt;

   // What the pending bubble announces: who is asked, and how much is sent. Read here so the
   // panel can show it before the worker has resolved the model.
   const iaassistant::Config shown = iaassistant::Config::load(iaassistant::Config::default_config_path());
   m_requestProvider = shown.api_provider.empty() ? "local" : shown.api_provider;
   m_requestModel = shown.model.empty() ? "auto" : shown.model;
   m_requestChars = full.size();
   m_requestStart = std::chrono::steady_clock::now();
   m_requestPending = true;
   m_busy = true;

   std::thread([this, full]() {
      const auto started = std::chrono::steady_clock::now();
      iaassistant::Config cfg = iaassistant::Config::load(iaassistant::Config::default_config_path());
      if (cfg.api_provider.empty())
         cfg.api_provider = "local";
      if (cfg.timeout_seconds < 60)
         cfg.timeout_seconds = 180;
      if (cfg.max_tokens < 128)
         cfg.max_tokens = 512; // the configured budget is the answer length: do not cut it short
      auto client = iaassistant::create_client(cfg);
      const string provider = client->provider_name();
      iaassistant::AIResult result = client->call(full);
      const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();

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
      line.meta = FormatSeconds(seconds) + " · " + provider + " · " + (result.model.empty() ? "auto"s : result.model);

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

void IAAssistantUI::ApplyLastReplyActions()
{
   string reply;
   for (auto it = m_chat.rbegin(); it != m_chat.rend(); ++it)
      if (it->role == ChatLine::Role::Assistant)
      {
         reply = it->text;
         break;
      }
   if (reply.empty())
   {
      m_liveUI.PushNotification(Tr("AI: no reply to apply"), 3000);
      return;
   }

   nlohmann::json payload;
   if (!FindActionJson(reply, payload))
   {
      m_liveUI.PushNotification(Tr("AI: no action block in the last reply"), 4000);
      return;
   }
   if (!payload.contains("actions") && payload.contains("action"))
      payload = nlohmann::json { { "actions", nlohmann::json::array({ payload }) } };
   if (!payload.contains("actions") || !payload["actions"].is_array())
   {
      m_liveUI.PushNotification(Tr("AI: the action block is not an action list"), 4000);
      return;
   }

   EditorUI &editor = m_liveUI.m_editorUI;
   PinTable *const table = editor.m_table != nullptr ? editor.m_table : (g_pplayer != nullptr ? g_pplayer->m_ptable : nullptr);
   if (table == nullptr)
   {
      m_liveUI.PushNotification(Tr("AI: no table open"), 3000);
      return;
   }
   if (table->IsLocked())
   {
      m_liveUI.PushNotification(Tr("AI: the table is locked"), 3000);
      return;
   }
   const bool editorOpen = m_liveUI.IsEditorUIOpened();

   const auto findPart = [table](const string &name) -> IEditable *
   {
      if (name.empty())
         return nullptr;
      for (IEditable *const part : table->GetParts())
         if (part->GetName() == name)
            return part;
      const string lower = lowerCase(name);
      for (IEditable *const part : table->GetParts())
         if (lowerCase(part->GetName()) == lower)
            return part;
      return nullptr;
   };

   int applied = 0;
   vector<string> errors;
   for (const auto &action : payload["actions"])
   {
      string error;
      if (!action.is_object() || !action.contains("action") || !action["action"].is_string())
      {
         errors.push_back("action without a name");
         continue;
      }
      const string kind = action["action"].get<string>();

      if (kind == "set_table_info")
      {
         const nlohmann::json fields = action.value("fields", nlohmann::json::object());
         if (!fields.is_object())
            error = "set_table_info: 'fields' is not an object";
         else
         {
            const auto set = [&fields](const char *key, string &target)
            {
               if (fields.contains(key) && fields[key].is_string())
               {
                  target = fields[key].get<string>();
                  return true;
               }
               return false;
            };
            bool changed = set("name", table->m_tableName);
            changed |= set("author", table->m_author);
            changed |= set("version", table->m_version);
            changed |= set("release_date", table->m_releaseDate);
            changed |= set("email", table->m_authorEMail);
            changed |= set("website", table->m_webSite);
            changed |= set("blurb", table->m_blurb);
            changed |= set("description", table->m_description);
            changed |= set("rules", table->m_rules);
            if (fields.contains("custom_info") && fields["custom_info"].is_object())
               for (const auto &[tag, value] : fields["custom_info"].items())
               {
                  const string content = value.is_string() ? value.get<string>() : value.dump();
                  bool replaced = false;
                  for (auto &[existingTag, existingContent] : table->m_customInfo)
                     if (existingTag == tag)
                     {
                        existingContent = content;
                        replaced = true;
                        break;
                     }
                  if (!replaced)
                     table->m_customInfo.emplace_back(tag, content);
                  changed = true;
               }
            if (changed)
               table->SetDirty(SaveDirtyState::Dirty);
            else
               error = "set_table_info: no known field";
         }
      }
      else if (kind == "set_script")
      {
         if (!action.contains("code") || !action["code"].is_string())
            error = "set_script: 'code' missing";
         else if (table->m_script_protected)
            error = "set_script: the script of this table is protected";
         else
         {
            table->m_script_text = action["code"].get<string>();
            table->SetDirtyScript(SaveDirtyState::Dirty);
         }
      }
      else if (kind == "add_part")
      {
         const string typeName = action.value("type", "");
         const ItemTypeEnum type = PartTypeFromName(typeName);
         if (!editorOpen)
            error = "add_part: the editor must be open";
         else if (type == eItemInvalid)
            error = "add_part: unknown part type '" + typeName + "'";
         else
         {
            const float x = action.value("x", 400.f);
            const float y = action.value("y", 800.f);
            editor.CreatePart(type, Vertex2D(x, y));
            IEditable *const created = (editor.m_selection.GetType() == Selection::S_EDITABLE && editor.m_selection.GetPart() != nullptr)
               ? editor.m_selection.GetPart()->GetEditable()
               : nullptr;
            if (created == nullptr)
               error = "add_part: the editor refused to create the part";
            else
            {
               if (action.contains("name") && action["name"].is_string())
                  created->SetName(action["name"].get<string>());
               table->SetDirty(SaveDirtyState::Dirty);
            }
         }
      }
      else if (kind == "move_part")
      {
         IEditable *const part = findPart(action.value("name", ""));
         if (!editorOpen)
            error = "move_part: the editor must be open";
         else if (part == nullptr)
            error = "move_part: part not found";
         else
         {
            const Vertex2D center = part->GetCenter();
            const Vertex2D target(action.value("x", center.x), action.value("y", center.y));
            part->Translate(Vertex2D(target.x - center.x, target.y - center.y));
            table->SetDirty(SaveDirtyState::Dirty);
            if (editor.m_renderer)
               editor.m_renderer->MarkStaticsDirty();
         }
      }
      else if (kind == "rename_part")
      {
         IEditable *const part = findPart(action.value("name", ""));
         const string newName = action.value("new_name", "");
         if (part == nullptr)
            error = "rename_part: part not found";
         else if (newName.empty())
            error = "rename_part: 'new_name' missing";
         else
         {
            part->SetName(newName);
            if (part->GetName() != newName)
               error = "rename_part: '" + newName + "' is already used";
            else
               table->SetDirty(SaveDirtyState::Dirty);
         }
      }
      else if (kind == "delete_part")
      {
         IEditable *const part = findPart(action.value("name", ""));
         if (!editorOpen)
            error = "delete_part: the editor must be open";
         else if (part == nullptr)
            error = "delete_part: part not found";
         else
         {
            const auto it = editor.m_editableMap.find(part);
            if (it == editor.m_editableMap.end())
               error = "delete_part: part is not editable";
            else
            {
               editor.SetSelection(Selection(it->second));
               editor.DeleteSelection();
               table->SetDirty(SaveDirtyState::Dirty);
            }
         }
      }
      else if (kind == "set_table_setting")
      {
         const string group = action.value("group", "");
         const string prop = action.value("prop", "");
         const auto propId = Settings::GetRegistry().GetPropertyId(group, prop);
         if (!propId.has_value())
            error = "set_table_setting: unknown setting '" + group + "." + prop + "'";
         else if (!action.contains("value"))
            error = "set_table_setting: 'value' missing";
         else
         {
            Settings &settings = table->GetSettings();
            const nlohmann::json &value = action["value"];
            switch (propId->type)
            {
            case VPX::Properties::PropertyRegistry::StoreType::Float:
               if (value.is_number())
                  settings.Set(*propId, value.get<float>(), true);
               else
                  error = "set_table_setting: a number is expected";
               break;
            case VPX::Properties::PropertyRegistry::StoreType::Int:
               if (value.is_number() || value.is_boolean())
                  settings.Set(*propId, value.is_boolean() ? (value.get<bool>() ? 1 : 0) : value.get<int>(), true);
               else
                  error = "set_table_setting: a number is expected";
               break;
            case VPX::Properties::PropertyRegistry::StoreType::String:
               if (value.is_string())
                  settings.Set(*propId, value.get<string>(), true);
               else
                  error = "set_table_setting: a string is expected";
               break;
            }
            if (error.empty())
               table->SetDirty(SaveDirtyState::Dirty);
         }
      }
      else
         error = "unknown action '" + kind + "'";

      if (error.empty())
         ++applied;
      else
         errors.push_back(error);
   }

   std::ostringstream report;
   report << Tr("Actions applied:") << ' ' << applied << " / " << payload["actions"].size();
   if (!errors.empty())
   {
      report << '\n' << Tr("Errors:");
      for (const string &error : errors)
         report << '\n' << "  - " << error;
   }
   m_chat.push_back({ ChatLine::Role::System, report.str(), NowStamp() });
   m_scrollToBottom = true;
   m_liveUI.PushNotification(applied > 0 ? Tr("AI: table updated") : Tr("AI: no action applied"), 4000);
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
   if (IconButtonInk(ICON_LC_ZAP, "##IAApply"))
      ApplyLastReplyActions();
   if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", Tr("Apply the json actions of the last reply to the table (info, script, parts, settings)"));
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

void IAAssistantUI::RenderChatLine(const ChatLine &line, const int id, const float dpi, const bool pending)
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
      background = ImGui::GetColorU32(pending ? ImVec4(0.15f, 0.19f, 0.15f, 1.f) : ImVec4(0.19f, 0.23f, 0.19f, 1.f));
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

   string header = line.when.empty() ? string(author) : string(author) + "  " + line.when;
   if (!line.meta.empty())
      header += "  ·  " + line.meta;
   if (pending)
      header = string(TrIcon(ICON_LC_TIMER, author)) + "  " + line.meta;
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

// The request is running: a bubble on the assistant side that says who is asked, since when and
// how much was sent, with the dots moving so the panel is visibly alive (a static line looked like
// a click that did nothing, especially with a slow model).
void IAAssistantUI::RenderPendingLine(const float dpi)
{
   static const char *const dots[] = { "", ".", "..", "..." };
   const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_requestStart).count();
   const int step = std::min(3, static_cast<int>(elapsed * 2.5));

   ChatLine line;
   line.role = ChatLine::Role::Assistant;
   char buffer[512];
   snprintf(buffer, sizeof(buffer), "%s%s\n%s", Tr("The assistant is writing"), dots[step],
      Tr("the field is disabled until the reply lands"));
   line.text = buffer;
   snprintf(buffer, sizeof(buffer), "%s · %s · %s", FormatSeconds(elapsed).c_str(), m_requestProvider.c_str(), m_requestModel.c_str());
   line.meta = buffer;
   RenderChatLine(line, -1, dpi, true);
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
   // EnterReturnsTrue is what makes InputText return true on Enter only: without it the return
   // value means "the buffer changed", so the message was sent on every typed letter.
   const bool submitted = ImGui::InputTextMultiline("##IAInput", &m_input, ImVec2(-1.f, inputHeight),
      ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CtrlEnterForNewLine);
   if (m_input.empty() && !ImGui::IsItemActive())
      ImGui::GetWindowDrawList()->AddText(ImVec2(inputPos.x + style.FramePadding.x + 2.f, inputPos.y + style.FramePadding.y),
         ImGui::GetColorU32(ImGuiCol_TextDisabled), Tr("Message the assistant…"));

   // While a request runs the button says so instead of greying out an unexplained "Send"
   const bool clicked = ImGui::Button(m_busy.load() ? TrIcon(ICON_LC_TIMER, "Waiting for the reply…").c_str() : TrIcon(ICON_LC_ARROW_UP, "Send").c_str());
   ImGui::SameLine();
   ImGui::TextDisabled("%s", m_busy.load() ? Tr("the answer arrives in the chat below") : Tr("Enter sends, Shift+Enter starts a new line"));
   ImGui::EndDisabled();

   if ((submitted || clicked) && !m_busy.load())
   {
      SendCurrentPrompt();
      m_focusInput = true;
   }
}

void IAAssistantUI::Update()
{
   // The replies are drained even when the panel is hidden: a request started before closing the
   // chat still ends with its answer (or its error notification) instead of staying pending.
   DrainPendingReplies();
   if (!m_isOpened)
      return;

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
   const bool busy = m_busy.load();
   string header = TrIcon(ICON_LC_ATOM, "AI Assistant");
   if (busy && m_requestPending)
      // The title itself says a request is running, even when the bubble is scrolled away
      header += "  —  " + FormatSeconds(std::chrono::duration<double>(std::chrono::steady_clock::now() - m_requestStart).count()) + "…";
   const string title = header + "###iaassistant";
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
         if (busy && m_requestPending)
            RenderPendingLine(dpi);
         if (m_scrollToBottom || AtBottom())
         {
            ImGui::SetScrollHereY(1.f);
            m_scrollToBottom = false;
         }
      }
      ImGui::EndChild();

      if (busy && m_requestPending)
      {
         // What is sent, where, and since when: the panel never looks idle during a request
         char status[256];
         snprintf(status, sizeof(status), "%s %s · %s · %zu %s", ICON_LC_TIMER, Tr("Request in progress"), m_requestProvider.c_str(), m_requestChars,
            Tr("characters sent"));
         ImGui::TextDisabled("%s", status);
      }
      RenderComposer(dpi);
   }
   ImGui::End();
   if (!open)
      Close();
}
