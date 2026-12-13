// license:GPLv3+

#include "core/stdafx.h"
#include "PluginsModal.h"

#include "core/I18n.h"
#include "core/Settings.h"
#include "core/VPApp.h"
#include "core/player.h"
#include "plugins/MsgPluginManager.h"
#include "ui/live/EditorUI.h"
#include "ui/live/IconsLucide.h"
#include "ui/live/LiveUI.h"

namespace VPX::EditorUI
{

using namespace I18n;

namespace
{
   // Translated title with a stable ImGui id, so the window keeps its state when the language changes
   std::string Title()
   {
      return TrIcon(ICON_LC_BOX, "Plugins") + "###plugins"s;
   }
}

PluginsModal::PluginsModal(EditorUI &editor)
   : m_editor(editor)
{
}

void PluginsModal::SetPluginEnabled(const std::string &pluginId, const bool enabled)
{
   MsgPI::MsgPluginManager &manager = m_editor.m_player->m_pluginManager;
   const std::shared_ptr<MsgPI::MsgPlugin> plugin = manager.GetPlugin(pluginId);
   if (plugin == nullptr)
      return;

   // Same setting as the in-game plugin page: it is stored in the table settings, so the
   // choice also applies next time the table is played
   if (const auto propId = Settings::GetRegistry().GetPropertyId("Plugin." + pluginId, "Enable"s); propId.has_value())
   {
      Settings &settings = m_editor.m_table->GetSettings();
      settings.Set(propId.value(), enabled, false);
      settings.SetModified(true);
   }

   if (enabled && !plugin->IsLoaded())
   {
      manager.LoadPlugin(*plugin);
      m_statusMessage = plugin->IsLoaded() ? plugin->m_name + " " + Tr("loaded") : std::string(Tr("Failed to load")) + " " + plugin->m_name;
   }
   else if (!enabled && plugin->IsLoaded())
   {
      // A plugin contributing to the script engine cannot be unloaded while the script runs
      // (same guard as the in-game plugin page)
      if (m_editor.m_player->m_scriptInterpreter != nullptr && m_editor.m_player->m_pluginAPI.IsScriptContributor(plugin->m_endpointId))
      {
         m_editor.m_player->m_scriptInterpreter->Stop(m_editor.m_table);
         ULONG refCount = m_editor.m_player->m_scriptInterpreter->Release();
         m_editor.m_player->m_scriptInterpreter = nullptr;
         assert(refCount == 0);
         m_editor.m_liveUI.PushNotification(Tr("The plugin you have disabled contributed to the script engine.\nTherefore, the script was stopped to prevent issues."), 5000);
      }
      manager.UnloadPlugin(*plugin);
      m_statusMessage = plugin->m_name + " " + Tr("unloaded");
   }
}

void PluginsModal::Render()
{
   if (!m_visible)
      return;

   const float dpi = m_editor.m_liveUI.GetDPI();
   ImGui::SetNextWindowSize(ImVec2(840.f * dpi, 0.f), ImGuiCond_FirstUseEver);
   ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
   const std::string title = Title();
   if (!ImGui::Begin(title.c_str(), &m_visible))
   {
      ImGui::End();
      return;
   }

   MsgPI::MsgPluginManager &manager = m_editor.m_player->m_pluginManager;
   const Settings &settings = m_editor.m_table->GetSettings();

   ImGui::TextUnformatted(Tr("Plugins found in the plugin folders of this installation."));
   ImGui::TextDisabled("%s", Tr("Unchecking a plugin unloads it immediately and disables it for this table."));
   ImGui::SeparatorText(Tr("Plugins"));

   const float listHeight = std::max(120.f * dpi, ImGui::GetContentRegionAvail().y - 120.f * dpi);
   if (ImGui::BeginTable("##plugins", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable, ImVec2(0.f, listHeight)))
   {
      ImGui::TableSetupScrollFreeze(0, 1);
      ImGui::TableSetupColumn(Tr("Enabled"), ImGuiTableColumnFlags_WidthFixed, 62.f * dpi);
      ImGui::TableSetupColumn(Tr("Plugin"));
      ImGui::TableSetupColumn(Tr("Version"), ImGuiTableColumnFlags_WidthFixed, 70.f * dpi);
      ImGui::TableSetupColumn(Tr("Author"), ImGuiTableColumnFlags_WidthFixed, 140.f * dpi);
      ImGui::TableSetupColumn(Tr("Library"));
      ImGui::TableSetupColumn(Tr("State"), ImGuiTableColumnFlags_WidthFixed, 70.f * dpi);
      ImGui::TableHeadersRow();

      for (const std::shared_ptr<MsgPI::MsgPlugin> &plugin : manager.GetPlugins())
      {
         if (plugin->m_id == "vpx"s) // Core VPX plugin: disabling it would break the application
            continue;
         const auto propId = Settings::GetRegistry().GetPropertyId("Plugin." + plugin->m_id, "Enable"s);
         bool enabled = propId.has_value() ? settings.GetBool(propId.value()) : plugin->IsLoaded();

         ImGui::PushID(plugin->m_id.c_str());
         ImGui::TableNextRow();

         ImGui::TableNextColumn();
         if (propId.has_value())
         {
            if (ImGui::Checkbox("##enabled", &enabled))
               SetPluginEnabled(plugin->m_id, enabled);
         }
         else
            ImGui::TextDisabled("—");

         ImGui::TableNextColumn();
         ImGui::TextUnformatted(plugin->m_name.c_str());
         if (!plugin->m_description.empty() && ImGui::IsItemHovered())
         {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.f);
            ImGui::TextUnformatted(plugin->m_description.c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
         }
         ImGui::TextDisabled("%s", plugin->m_id.c_str());

         ImGui::TableNextColumn();
         ImGui::TextUnformatted(plugin->m_version.c_str());

         ImGui::TableNextColumn();
         ImGui::TextUnformatted(plugin->m_author.c_str());

         ImGui::TableNextColumn();
         if (plugin->IsDynamicallyLinked())
         {
            const std::string &library = plugin->m_library;
            const size_t separator = library.find_last_of("/\\");
            ImGui::TextUnformatted(separator == std::string::npos ? library.c_str() : library.c_str() + separator + 1);
            if (ImGui::IsItemHovered())
               ImGui::SetTooltip("%s", library.c_str());
         }
         else
            ImGui::TextDisabled("%s", Tr("built-in"));

         ImGui::TableNextColumn();
         if (plugin->IsLoaded())
            ImGui::TextUnformatted(Tr("loaded"));
         else
            ImGui::TextDisabled("%s", Tr("unloaded"));
         ImGui::PopID();
      }
      ImGui::EndTable();
   }

   if (!m_statusMessage.empty())
      ImGui::TextUnformatted(m_statusMessage.c_str());
   else
      ImGui::NewLine();

   if (g_app != nullptr)
   {
      ImGui::TextDisabled("%s", Tr("Plugin folders:"));
      for (const std::filesystem::path &folder : g_app->m_fileLocator.GetPluginFolders())
         ImGui::TextDisabled("  %s", folder.string().c_str());
   }
   ImGui::TextDisabled("%s", Tr("Plugin contributed settings are edited from the in-game UI (F12)."));

   if (ImGui::Button(Tr("Close")))
      m_visible = false;

   ImGui::End();
}

}
