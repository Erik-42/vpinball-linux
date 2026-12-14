// license:GPLv3+

#include "core/stdafx.h"
#include "IAAssistantPrefsModal.h"

#include "core/I18n.h"

#include "imgui/imgui.h"
#include "imgui/imgui_stdlib.h"
#include "plugins/iaassistant/common.h"
#include "ui/live/EditorUI.h"
#include "ui/live/IconsLucide.h"
#include "ui/live/LiveUI.h"

#include <algorithm>
#include <thread>

namespace VPX::EditorUI
{

using namespace I18n;

namespace
{
   std::string Title()
   {
      return TrIcon(ICON_LC_SLIDERS_HORIZONTAL, "AI Assistant Preferences") + "###ia_prefs"s;
   }

   int IndexOf(const std::vector<std::string> &values, const std::string &value)
   {
      const auto it = std::ranges::find(values, value);
      return it == values.end() ? -1 : static_cast<int>(it - values.begin());
   }
}

IAAssistantPrefsModal::IAAssistantPrefsModal(EditorUI &editor)
   : m_editor(editor)
{
}

IAAssistantPrefsModal::~IAAssistantPrefsModal()
{
   m_alive = false;
   for (int i = 0; i < 100 && m_busy.load(); ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

void IAAssistantPrefsModal::Show()
{
   if (!m_visible)
   {
      m_visible = true;
      Load();
   }
}

void IAAssistantPrefsModal::Load()
{
   const iaassistant::Config cfg = iaassistant::Config::load(iaassistant::Config::default_config_path());

   m_providers = iaassistant::known_providers();
   const std::string provider = iaassistant::normalize_provider(cfg.api_provider);
   m_providerIndex = IndexOf(m_providers, provider);
   if (m_providerIndex < 0)
   {
      // A provider typed by hand (a custom OpenAI-compatible server) stays selectable
      m_providers.push_back(provider);
      m_providerIndex = static_cast<int>(m_providers.size()) - 1;
   }
   m_baseUrl = cfg.api_base_url;
   m_apiKey = cfg.api_key;
   m_model = cfg.model.empty() ? "llama3.1:latest"s : cfg.model;
   m_maxTokens = cfg.max_tokens;
   m_temperature = static_cast<float>(cfg.temperature);
   m_timeout = cfg.timeout_seconds;
   m_discoverLocal = cfg.discover_local;

   m_profiles.clear();
   for (const iaassistant::ProviderProfile &profile : cfg.profiles)
      m_profiles.push_back(profile.name);
   m_profileName = cfg.active_profile;
   m_profileIndex = IndexOf(m_profiles, m_profileName);
   if (m_profileIndex < 0 && !m_profiles.empty())
      m_profileIndex = 0;
   m_modelList.clear();
}

void IAAssistantPrefsModal::Save()
{
   const std::string path = iaassistant::Config::default_config_path();
   iaassistant::Config cfg = iaassistant::Config::load(path);

   cfg.api_provider = m_providers.empty() || m_providerIndex < 0 ? "local"s : m_providers[m_providerIndex];
   cfg.api_base_url = m_baseUrl;
   cfg.api_key = m_apiKey;
   cfg.model = m_model;
   cfg.max_tokens = std::max(32, m_maxTokens);
   cfg.temperature = std::clamp(m_temperature, 0.f, 2.f);
   cfg.timeout_seconds = std::max(5, m_timeout);
   cfg.discover_local = m_discoverLocal;
   if (!m_profileName.empty())
   {
      // The typed name is authoritative: create the profile when it is new, otherwise the
      // plugin would rename it after its provider (that behaviour is for the F12 page).
      const auto it = std::ranges::find_if(cfg.profiles, [this](const iaassistant::ProviderProfile &profile) { return profile.name == m_profileName; });
      if (it == cfg.profiles.end())
         cfg.profiles.push_back(iaassistant::ProviderProfile { m_profileName, cfg.api_provider, cfg.api_base_url, cfg.api_key, cfg.model });
      cfg.active_profile = m_profileName;
   }

   if (cfg.save(path))
   {
      m_status = Tr("Saved") + ": "s + path + " — "s + Tr("the next message uses this connection");
      m_editor.m_liveUI.PushNotification(Tr("AI: preferences saved"), 3000);
      const std::string active = cfg.active_profile;
      Load();
      m_profileName = active;
      m_profileIndex = std::max(0, IndexOf(m_profiles, active));
   }
   else
   {
      m_status = Tr("Unable to write the configuration file");
      m_editor.m_liveUI.PushNotification(Tr("AI: could not save the preferences"), 4000);
   }
}

void IAAssistantPrefsModal::UseProfile(const std::string &name)
{
   const std::string path = iaassistant::Config::default_config_path();
   iaassistant::Config cfg = iaassistant::Config::load(path);
   cfg.sync_active_profile();
   if (!cfg.use_profile(name))
      return;
   m_baseUrl = cfg.api_base_url;
   m_apiKey = cfg.api_key;
   m_model = cfg.model;
   if (const int index = IndexOf(m_providers, iaassistant::normalize_provider(cfg.api_provider)); index >= 0)
      m_providerIndex = index;
   m_profileName = name;
   m_status = Tr("Profile loaded") + ": "s + name;
}

void IAAssistantPrefsModal::RefreshModels()
{
   if (m_busy.load())
      return;

   iaassistant::Config cfg;
   cfg.api_provider = m_providers.empty() || m_providerIndex < 0 ? "local"s : m_providers[m_providerIndex];
   cfg.api_base_url = m_baseUrl;
   cfg.api_key = m_apiKey;
   cfg.model = m_model;
   cfg.timeout_seconds = std::max(5, m_timeout);
   cfg.discover_local = m_discoverLocal;

   m_busy = true;
   m_status = Tr("Looking for the available models…");
   std::thread([this, cfg]() {
      std::vector<std::string> models = iaassistant::list_models(cfg);
      {
         std::lock_guard<std::mutex> lock(m_mutex);
         m_pendingModels = std::move(models);
         m_pendingStatus = m_pendingModels.empty() ? std::string("No model found: check the endpoint, the server and the key")
                                                   : std::string("Models listed");
         m_hasPendingModels = true;
      }
      m_busy = false;
   }).detach();
}

void IAAssistantPrefsModal::DrainModels()
{
   std::vector<std::string> models;
   std::string status;
   {
      std::lock_guard<std::mutex> lock(m_mutex);
      if (!m_hasPendingModels)
         return;
      models = std::move(m_pendingModels);
      status = std::move(m_pendingStatus);
      m_pendingModels.clear();
      m_hasPendingModels = false;
   }
   m_modelList = std::move(models);
   m_status = status;
}

void IAAssistantPrefsModal::Render()
{
   if (!m_visible)
      return;
   DrainModels();

   const float dpi = m_editor.m_liveUI.GetDPI();
   ImGui::SetNextWindowSize(ImVec2(560.f * dpi, 520.f * dpi), ImGuiCond_FirstUseEver);
   if (!ImGui::Begin(Title().c_str(), &m_visible))
   {
      ImGui::End();
      return;
   }

   ImGui::TextWrapped("%s", Tr("Connection used by the assistant for the next messages. The same settings drive the in-game page (F12 > Plugins > IA Assistant)."));

   ImGui::SeparatorText(Tr("Connection"));
   ImGui::SetNextItemWidth(-1.f);
   if (ImGui::BeginCombo("##provider", m_providers.empty() ? "local" : m_providers[std::max(0, m_providerIndex)].c_str()))
   {
      for (int i = 0; i < static_cast<int>(m_providers.size()); ++i)
      {
         const std::string label = m_providers[i] + "  (" + iaassistant::provider_default_base(m_providers[i]) + ")"s;
         if (ImGui::Selectable(label.c_str(), i == m_providerIndex))
            m_providerIndex = i;
      }
      ImGui::EndCombo();
   }
   if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", Tr("Provider (Ollama, OpenAI-compatible server, hosted API…)"));

   ImGui::SetNextItemWidth(-1.f);
   ImGui::InputTextWithHint("##endpoint", Tr("Endpoint (empty: the provider default)"), &m_baseUrl);

   ImGui::SetNextItemWidth(-1.f);
   ImGui::InputTextWithHint("##apikey", Tr("API key (empty for a local server)"), &m_apiKey,
      m_showKey ? ImGuiInputTextFlags_None : ImGuiInputTextFlags_Password);
   ImGui::Checkbox(Tr("Show the key"), &m_showKey);

   ImGui::SetNextItemWidth(-160.f * dpi);
   ImGui::InputTextWithHint("##model", Tr("Model"), &m_model);
   ImGui::SameLine();
   ImGui::BeginDisabled(m_busy.load());
   if (ImGui::Button(TrIcon(ICON_LC_REFRESH_CW, "List models").c_str()))
      RefreshModels();
   ImGui::EndDisabled();
   if (!m_modelList.empty())
   {
      ImGui::SetNextItemWidth(-1.f);
      if (ImGui::BeginCombo("##modellist", Tr("Models found on the endpoint")))
      {
         for (const std::string &name : m_modelList)
            if (ImGui::Selectable(name.c_str(), name == m_model))
               m_model = name;
         ImGui::EndCombo();
      }
   }

   ImGui::SeparatorText(Tr("Generation"));
   ImGui::SetNextItemWidth(180.f * dpi);
   ImGui::SliderFloat(Tr("Temperature"), &m_temperature, 0.f, 2.f, "%.2f");
   ImGui::SetNextItemWidth(180.f * dpi);
   ImGui::InputInt(Tr("Max tokens"), &m_maxTokens, 16, 64);
   ImGui::SetNextItemWidth(180.f * dpi);
   ImGui::InputInt(Tr("Timeout (s)"), &m_timeout, 5, 30);
   ImGui::Checkbox(Tr("Also look for local AI servers"), &m_discoverLocal);

   ImGui::SeparatorText(Tr("Profiles"));
   ImGui::SetNextItemWidth(-160.f * dpi);
   if (ImGui::BeginCombo("##profile", m_profileName.empty() ? "-" : m_profileName.c_str()))
   {
      for (int i = 0; i < static_cast<int>(m_profiles.size()); ++i)
         if (ImGui::Selectable(m_profiles[i].c_str(), m_profiles[i] == m_profileName))
         {
            m_profileIndex = i;
            UseProfile(m_profiles[i]);
         }
      ImGui::EndCombo();
   }
   ImGui::SetNextItemWidth(-160.f * dpi);
   ImGui::InputTextWithHint("##profilename", Tr("Profile name (a new name creates a profile)"), &m_profileName);

   if (ImGui::Button(TrIcon(ICON_LC_SAVE, "Save").c_str()))
      Save();
   ImGui::SameLine();
   if (ImGui::Button(Tr("Reload")))
      Load();
   ImGui::SameLine();
   if (ImGui::Button(Tr("Close")))
      m_visible = false;

   if (!m_status.empty())
   {
      ImGui::Separator();
      ImGui::TextWrapped("%s", m_status.c_str());
   }
   ImGui::End();
}

}
