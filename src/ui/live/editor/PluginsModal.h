// license:GPLv3+

#pragma once

#include <string>

namespace VPX::EditorUI
{

class EditorUI;

// Tool window listing the plugins found in the plugin folders of this installation:
// their metadata, whether the table enables them and whether they are loaded right now,
// with commands to load or unload them without restarting the editor.
//
// The enable state is the 'Plugin.<id>.Enable' setting, stored in the table settings
// (companion .ini file) exactly like the in-game plugin page does, so the same choice
// applies when the table is played.
class PluginsModal
{
public:
   explicit PluginsModal(EditorUI &editor);

   void Show()
   {
      m_visible = true;
      m_statusMessage.clear();
   }
   void Close() { m_visible = false; }
   bool IsVisible() const { return m_visible; }

   void Render();

private:
   // Persist the setting and load/unload the plugin
   void SetPluginEnabled(const std::string &pluginId, bool enabled);

   EditorUI &m_editor;
   bool m_visible = false;
   std::string m_statusMessage;
};

}
