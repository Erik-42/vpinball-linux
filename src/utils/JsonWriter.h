// license:GPLv3+

#pragma once

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

// Minimal streaming JSON writer, used by the command line tools (metrics dump, table audit)
// so they can produce a machine readable document without pulling a JSON library.
//
// Usage:
//    VPX::Json::Writer json;
//    json.BeginObject().Key("table").Value(path).Key("frames").Value(1200).EndObject();
//    std::ofstream(file) << json.Str();
namespace VPX::Json
{

// Escape a string for a JSON string literal (quotes, backslashes and control characters)
inline std::string Escape(const std::string &text)
{
   std::string escaped;
   escaped.reserve(text.size() + 8);
   for (const char c : text)
   {
      switch (c)
      {
      case '"': escaped += "\\\""; break;
      case '\\': escaped += "\\\\"; break;
      case '\n': escaped += "\\n"; break;
      case '\r': escaped += "\\r"; break;
      case '\t': escaped += "\\t"; break;
      default:
         if (static_cast<unsigned char>(c) < 0x20)
         {
            char buffer[8];
            std::snprintf(buffer, sizeof(buffer), "\\u%04x", static_cast<unsigned char>(c));
            escaped += buffer;
         }
         else
            escaped += c;
         break;
      }
   }
   return escaped;
}

class Writer
{
public:
   Writer &BeginObject()
   {
      Open('{');
      return *this;
   }
   Writer &EndObject()
   {
      Close('}');
      return *this;
   }
   Writer &BeginArray(const char *key = nullptr)
   {
      if (key != nullptr)
         Key(key);
      Open('[');
      return *this;
   }
   Writer &EndArray()
   {
      Close(']');
      return *this;
   }

   Writer &Key(const char *key)
   {
      Separator();
      m_out += '"';
      m_out += Escape(key);
      m_out += "\": ";
      m_pendingKey = true;
      return *this;
   }

   Writer &Value(const std::string &value) { Raw('"' + Escape(value) + '"'); return *this; }
   Writer &Value(const char *value) { Raw('"' + Escape(value ? value : "") + '"'); return *this; }
   Writer &Value(const bool value) { Raw(value ? "true" : "false"); return *this; }
   Writer &Value(const int value) { Raw(std::to_string(value)); return *this; }
   Writer &Value(const unsigned int value) { Raw(std::to_string(value)); return *this; }
   Writer &Value(const long long value) { Raw(std::to_string(value)); return *this; }
   Writer &Value(const size_t value) { Raw(std::to_string(value)); return *this; }
   Writer &Value(const double value, const int decimals = 3)
   {
      char buffer[64];
      std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
      Raw(buffer);
      return *this;
   }

   // Insert an already formatted value (typically a nested document produced by another writer),
   // shifting its continuation lines to the current depth so the result stays readable
   Writer &RawValue(const std::string &json)
   {
      Separator();
      for (const char c : json)
      {
         m_out += c;
         if (c == '\n')
            m_out.append(m_indent, ' ');
      }
      return *this;
   }

   const std::string &Str() const { return m_out; }

private:
   void Open(const char bracket)
   {
      Separator();
      m_out += bracket;
      m_levels.push_back({ 0, bracket == '[' });
      m_indent += 2;
      m_pendingKey = false;
   }

   void Close(const char bracket)
   {
      const bool isArray = !m_levels.empty() && m_levels.back().second;
      const size_t count = m_levels.empty() ? 0 : m_levels.back().first;
      if (!m_levels.empty())
         m_levels.pop_back();
      m_indent -= 2;
      if (count > 0)
      {
         m_out += '\n';
         m_out.append(m_indent, ' ');
      }
      m_out += bracket;
      m_pendingKey = false;
   }

   void Separator()
   {
      if (m_pendingKey)
      {
         m_pendingKey = false;
         return;
      }
      if (m_levels.empty())
         return;
      if (m_levels.back().first++ > 0)
         m_out += ',';
      m_out += '\n';
      m_out.append(m_indent, ' ');
   }

   void Raw(const std::string &value)
   {
      Separator();
      m_out += value;
   }

   std::string m_out;
   std::vector<std::pair<size_t, bool>> m_levels; // (value count, is array) per nesting level
   size_t m_indent = 0;
   bool m_pendingKey = false;
};

} // namespace VPX::Json
