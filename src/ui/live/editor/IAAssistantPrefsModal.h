// license:GPLv3+

#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace VPX::EditorUI
{

class EditorUI;

// Editor side preferences of the IA Assistant: provider, endpoint, API key, model and
// generation parameters, plus the connection profiles. The values live in the same file as
// the plugin settings (<config>/vpinball/iaassistant.conf, mode 0600), so the editor and the
// in-game F12 page always describe the same connection; a change applies to the next chat
// message without restarting the editor.
class IAAssistantPrefsModal
{
public:
   explicit IAAssistantPrefsModal(EditorUI &editor);
   ~IAAssistantPrefsModal();

   void Show();
   void Close() { m_visible = false; }
   bool IsVisible() const { return m_visible; }

   void Render();

private:
   void Load();      // reads the config file into the fields
   void Save();      // writes the fields back, keeping the other profiles
   void UseProfile(const std::string &name);
   void RefreshModels(); // lists the models reachable from the endpoint (worker thread)
   void DrainModels();

   EditorUI &m_editor;
   bool m_visible = false;

   // Connection (flattened fields of the active profile)
   std::vector<std::string> m_providers; // known provider ids, in display order
   int m_providerIndex = 0;
   std::string m_baseUrl;
   std::string m_apiKey;
   bool m_showKey = false;
   std::string m_model;
   int m_maxTokens = 320;
   float m_temperature = 0.3f;
   int m_timeout = 180;
   bool m_discoverLocal = true;

   // Profiles: one connection preset per server / account
   std::vector<std::string> m_profiles;
   int m_profileIndex = 0;
   std::string m_profileName;

   std::vector<std::string> m_modelList; // filled by RefreshModels
   std::string m_status;

   std::atomic<bool> m_busy { false };
   std::atomic<bool> m_alive { true };
   std::mutex m_mutex;
   std::vector<std::string> m_pendingModels;
   std::string m_pendingStatus;
   bool m_hasPendingModels = false;
};

}
