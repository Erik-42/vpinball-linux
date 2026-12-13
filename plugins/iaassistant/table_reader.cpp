// license:GPLv3+
// IA Assistant — read real table content (.vpx OLE container, .vpz pack archive)
//
// .vpx / .vpt are OLE structured storages:
//   GameStg/Version            int32 load file version
//   GameStg/GameData           chunk stream: SECB (protection), CODE (VBS script)
//   GameStg/GameItem<id>       one stream per part: int32 item type, then chunks (NAME, …)
//   GameStg/Image|Sound|Collection<id>
//   TableInfo/TableName, AuthorName, TableVersion, TableDescription, …
//
// .vpz packs are zip archives holding table.json, script.vbs and parts/.
// This file only decodes raw formats; shaping into a TableAnalysis is done by
// table_analyzer.cpp.

#include "table_reader.h"

#include "miniz/miniz.h"
#include "pole/pole.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace iaassistant {
namespace {

constexpr size_t kMaxStreamBytes = 32u * 1024u * 1024u; // guard against monster streams
constexpr size_t kMaxItemBytes = 4u * 1024u * 1024u;

constexpr uint32_t make_tag(const char (&tag)[5])
{
   return static_cast<uint32_t>(static_cast<unsigned char>(tag[0]))
      | (static_cast<uint32_t>(static_cast<unsigned char>(tag[1])) << 8)
      | (static_cast<uint32_t>(static_cast<unsigned char>(tag[2])) << 16)
      | (static_cast<uint32_t>(static_cast<unsigned char>(tag[3])) << 24);
}

constexpr uint32_t TAG_CODE = make_tag("CODE");
constexpr uint32_t TAG_SECB = make_tag("SECB");
constexpr uint32_t TAG_NAME = make_tag("NAME");

constexpr uint32_t DISABLE_SCRIPT_EDITING = 0x00000002u;
constexpr uint32_t DISABLE_EVERYTHING = 0x80000000u;

uint32_t le_u32(const char* p)
{
   const auto* b = reinterpret_cast<const unsigned char*>(p);
   return static_cast<uint32_t>(b[0]) | (static_cast<uint32_t>(b[1]) << 8)
      | (static_cast<uint32_t>(b[2]) << 16) | (static_cast<uint32_t>(b[3]) << 24);
}

int32_t le_i32(const char* p)
{
   return static_cast<int32_t>(le_u32(p));
}

std::string trim(const std::string& s)
{
   const auto first = s.find_first_not_of(" \t\r\n");
   if (first == std::string::npos)
      return {};
   const auto last = s.find_last_not_of(" \t\r\n");
   return s.substr(first, last - first + 1);
}

std::string utf16le_to_utf8(const std::string& raw)
{
   std::string out;
   out.reserve(raw.size());
   for (size_t i = 0; i + 1 < raw.size(); i += 2) {
      const uint32_t cp = static_cast<unsigned char>(raw[i])
         | (static_cast<uint32_t>(static_cast<unsigned char>(raw[i + 1])) << 8);
      if (cp == 0)
         continue;
      if (cp < 0x80) {
         out += static_cast<char>(cp);
      } else if (cp < 0x800) {
         out += static_cast<char>(0xC0 | (cp >> 6));
         out += static_cast<char>(0x80 | (cp & 0x3F));
      } else {
         out += static_cast<char>(0xE0 | (cp >> 12));
         out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
         out += static_cast<char>(0x80 | (cp & 0x3F));
      }
   }
   return out;
}

// TableInfo streams are plain text, but some tables store UTF-16 names.
std::string decode_text(std::string raw)
{
   size_t evenNuls = 0;
   size_t oddNuls = 0;
   for (size_t i = 0; i < raw.size(); ++i)
      ((i % 2 == 0) ? evenNuls : oddNuls) += (raw[i] == '\0') ? 1 : 0;
   // UTF-16LE ASCII text only has NUL bytes on the high (odd) byte.
   if (raw.size() >= 4 && evenNuls == 0 && oddNuls > 0 && oddNuls * 3 >= raw.size() / 2)
      return trim(utf16le_to_utf8(raw));
   while (!raw.empty() && raw.back() == '\0')
      raw.pop_back();
   return trim(raw);
}

bool is_valid_utf8(const std::string& text)
{
   size_t i = 0;
   while (i < text.size()) {
      const unsigned char c = static_cast<unsigned char>(text[i]);
      size_t extra = 0;
      if (c < 0x80) {
         ++i;
         continue;
      }
      if ((c & 0xE0) == 0xC0) extra = 1;
      else if ((c & 0xF0) == 0xE0) extra = 2;
      else if ((c & 0xF8) == 0xF0) extra = 3;
      else return false;
      if (i + extra >= text.size())
         return false;
      for (size_t k = 1; k <= extra; ++k)
         if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80)
            return false;
      i += extra + 1;
   }
   return true;
}

// Table scripts are often stored as Windows-1252/Latin-1; models expect UTF-8.
std::string latin1_to_utf8(const std::string& raw)
{
   std::string out;
   out.reserve(raw.size() + raw.size() / 8);
   for (const unsigned char c : raw) {
      if (c < 0x80) {
         out += static_cast<char>(c);
      } else {
         out += static_cast<char>(0xC0 | (c >> 6));
         out += static_cast<char>(0x80 | (c & 0x3F));
      }
   }
   return out;
}

std::string decode_script(std::string raw)
{
   if (raw.find("\xEF\xBB\xBF") == 0) // UTF-8 BOM
      raw.erase(0, 3);
   return is_valid_utf8(raw) ? raw : latin1_to_utf8(raw);
}

bool looks_like_vbs(const std::string& text)
{
   if (text.size() < 16)
      return false;
   size_t printable = 0;
   for (const unsigned char c : text)
      printable += (c == '\n' || c == '\r' || c == '\t' || (c >= 0x20 && c != 0x7F)) ? 1 : 0;
   if (printable * 10 < text.size() * 9)
      return false;
   return text.find("Sub ") != std::string::npos || text.find("Dim ") != std::string::npos
      || text.find("Function ") != std::string::npos || text.find("'") != std::string::npos;
}

bool read_stream(POLE::Storage& storage, const std::string& name, std::string& out, size_t maxBytes = kMaxStreamBytes)
{
   if (!storage.exists(name))
      return false;
   POLE::Stream stream(&storage, name);
   if (stream.fail())
      return false;
   const auto size = stream.size();
   if (size == 0 || size > maxBytes)
      return false;
   out.assign(static_cast<size_t>(size), '\0');
   const auto read = stream.read(reinterpret_cast<unsigned char*>(out.data()), size);
   out.resize(static_cast<size_t>(read));
   return read > 0;
}

std::string read_meta(POLE::Storage& storage, const char* key)
{
   std::string raw;
   if (!read_stream(storage, std::string("TableInfo/") + key, raw, 64u * 1024u))
      return {};
   return decode_text(std::move(raw));
}

// GameData is a chunk stream: [uint32 size][4-byte tag][payload], size includes the tag.
// Legacy writers leave the CODE chunk size at 4 and append [uint32 len][text] after it.
std::string extract_code(const std::string& data, bool& protected_script)
{
   std::string script;
   size_t off = 0;
   while (off + 8 <= data.size()) {
      const uint32_t size = le_u32(data.data() + off);
      const uint32_t tag = le_u32(data.data() + off + 4);

      if (tag == TAG_SECB && size >= 4) {
         const size_t payload = off + 8;
         const size_t payloadLen = size - 4;
         // ProtectionData: int32 fileversion, int32 size, paraphrase[24], uint32 flags, …
         if (payloadLen >= 36 && payload + 36 <= data.size()) {
            const uint32_t flags = le_u32(data.data() + payload + 32);
            if ((flags & DISABLE_EVERYTHING) != 0 || (flags & DISABLE_SCRIPT_EDITING) != 0)
               protected_script = true;
         }
      }

      if (tag == TAG_CODE) {
         if (size >= 8 && off + 4 + size <= data.size()) {
            // Inner layout: [uint32 len][text]
            const char* payload = data.data() + off + 8;
            const size_t payloadLen = size - 4;
            const uint32_t len = le_u32(payload);
            if (len > 0 && 4u + len <= payloadLen)
               script.assign(payload + 4, len);
            else
               script.assign(payload + 4, payloadLen >= 4 ? payloadLen - 4 : 0);
            off += 4 + size;
            break;
         }
         if (size == 4 && off + 12 <= data.size()) {
            const uint32_t len = le_u32(data.data() + off + 8);
            if (off + 12 + len <= data.size()) {
               script.assign(data.data() + off + 12, len);
               off += 12 + len;
               continue;
            }
         }
         break;
      }

      if (size < 4 || off + 4 + size > data.size())
         break;
      off += 4 + size;
   }

   script = decode_script(script);

   if (!script.empty() && !looks_like_vbs(script)) {
      // Encrypted or not really a script: do not feed noise to the model.
      protected_script = true;
      script.clear();
   }
   return script;
}

std::string extract_item_name(const std::string& stream)
{
   // Item stream: int32 item type, then chunks.
   size_t off = 4;
   while (off + 8 <= stream.size()) {
      const uint32_t size = le_u32(stream.data() + off);
      if (size < 4 || off + 4 + size > stream.size())
         break;
      const uint32_t tag = le_u32(stream.data() + off + 4);
      if (tag == TAG_NAME) {
         const char* payload = stream.data() + off + 8;
         const size_t payloadLen = size - 4;
         if (payloadLen >= 4) {
            const uint32_t len = le_u32(payload);
            if (4u + len <= payloadLen)
               return utf16le_to_utf8(std::string(payload + 4, len));
         }
      }
      off += 4 + size;
   }
   return {};
}

bool starts_with(const std::string& value, const char* prefix)
{
   const size_t len = std::strlen(prefix);
   return value.size() >= len && value.compare(0, len, prefix) == 0;
}

} // namespace

std::string item_type_name(uint32_t item_type)
{
   switch (static_cast<ItemType>(item_type)) {
   case ItemType::Surface: return "Wall";
   case ItemType::Flipper: return "Flipper";
   case ItemType::Timer: return "Timer";
   case ItemType::Plunger: return "Plunger";
   case ItemType::Textbox: return "Textbox";
   case ItemType::Bumper: return "Bumper";
   case ItemType::Trigger: return "Trigger";
   case ItemType::Light: return "Light";
   case ItemType::Kicker: return "Kicker";
   case ItemType::Decal: return "Decal";
   case ItemType::Gate: return "Gate";
   case ItemType::Spinner: return "Spinner";
   case ItemType::Ramp: return "Ramp";
   case ItemType::Table: return "Table";
   case ItemType::LightCenter: return "LightCenter";
   case ItemType::DragPoint: return "DragPoint";
   case ItemType::Collection: return "Collection";
   case ItemType::DispReel: return "DispReel";
   case ItemType::LightSeq: return "LightSeq";
   case ItemType::Primitive: return "Primitive";
   case ItemType::Flasher: return "Flasher";
   case ItemType::Rubber: return "Rubber";
   case ItemType::HitTarget: return "Target";
   case ItemType::Ball: return "Ball";
   case ItemType::PartGroup: return "PartGroup";
   }
   return "Item" + std::to_string(item_type);
}

TableElement::Type item_type_category(uint32_t item_type)
{
   switch (static_cast<ItemType>(item_type)) {
   case ItemType::Bumper: return TableElement::Type::BUMPER;
   case ItemType::Flipper: return TableElement::Type::FLIPPER;
   case ItemType::HitTarget: return TableElement::Type::TARGET;
   case ItemType::Kicker: return TableElement::Type::KICKER;
   case ItemType::Light: return TableElement::Type::LIGHT;
   case ItemType::Trigger: return TableElement::Type::TRIGGER;
   case ItemType::Surface:
   case ItemType::Ramp:
   case ItemType::Rubber: return TableElement::Type::WALL;
   case ItemType::Decal: return TableElement::Type::DECAL;
   case ItemType::Textbox: return TableElement::Type::TEXTBOX;
   default: return TableElement::Type::OTHER;
   }
}

std::string part_type_name(const std::string& type)
{
   static const std::map<std::string, std::string> names = {
      { "bumper", "Bumper" }, { "flipper", "Flipper" }, { "timer", "Timer" }, { "plunger", "Plunger" },
      { "textbox", "Textbox" }, { "trigger", "Trigger" }, { "light", "Light" }, { "kicker", "Kicker" },
      { "drain", "Kicker" }, { "decal", "Decal" }, { "gate", "Gate" }, { "spinner", "Spinner" },
      { "ramp", "Ramp" }, { "wall", "Wall" }, { "rubber", "Rubber" }, { "surface", "Surface" },
      { "hittarget", "Target" }, { "droptarget", "Target" }, { "target", "Target" },
      { "partgroup", "PartGroup" }, { "primitive", "Primitive" }, { "flasher", "Flasher" },
      { "lightseq", "LightSeq" }, { "dispreel", "DispReel" }, { "collection", "Collection" },
      { "ball", "Ball" },
   };
   const auto it = names.find(type);
   if (it != names.end())
      return it->second;
   if (type.empty())
      return "Part";
   std::string out = type;
   out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
   return out;
}

TableElement::Type part_type_category(const std::string& type)
{
   if (type == "bumper") return TableElement::Type::BUMPER;
   if (type == "flipper") return TableElement::Type::FLIPPER;
   if (type == "target" || type == "hittarget" || type == "droptarget") return TableElement::Type::TARGET;
   if (type == "drain") return TableElement::Type::DRAIN;
   if (type == "kicker") return TableElement::Type::KICKER;
   if (type == "light") return TableElement::Type::LIGHT;
   if (type == "trigger") return TableElement::Type::TRIGGER;
   if (type == "wall" || type == "rubber" || type == "ramp" || type == "surface") return TableElement::Type::WALL;
   if (type == "decal") return TableElement::Type::DECAL;
   if (type == "textbox") return TableElement::Type::TEXTBOX;
   return TableElement::Type::OTHER;
}

bool is_ole_container(const std::string& path)
{
   std::ifstream in(path, std::ios::binary);
   if (!in)
      return false;
   char magic[4] {};
   in.read(magic, 4);
   return in.gcount() == 4 && static_cast<unsigned char>(magic[0]) == 0xD0
      && static_cast<unsigned char>(magic[1]) == 0xCF && static_cast<unsigned char>(magic[2]) == 0x11
      && static_cast<unsigned char>(magic[3]) == 0xE0;
}

bool is_zip_archive(const std::string& path)
{
   std::ifstream in(path, std::ios::binary);
   if (!in)
      return false;
   char magic[4] {};
   in.read(magic, 4);
   return in.gcount() == 4 && magic[0] == 'P' && magic[1] == 'K'
      && (magic[2] == 3 || magic[2] == 5) && (magic[3] == 4 || magic[3] == 6);
}

RawTable read_ole_table(const std::string& path)
{
   RawTable raw;
   raw.format = "VPX (OLE)";

   POLE::Storage storage(path.c_str());
   if (!storage.open() || storage.result() != POLE::Storage::Ok) {
      raw.error = "Not a readable Visual Pinball container";
      return raw;
   }

   std::string version;
   if (read_stream(storage, "GameStg/Version", version, 16) && version.size() >= 4)
      raw.load_version = le_i32(version.data());

   raw.name = read_meta(storage, "TableName");
   raw.version = read_meta(storage, "TableVersion");
   raw.author = read_meta(storage, "AuthorName");
   raw.description = read_meta(storage, "TableDescription");

   std::string gameData;
   if (read_stream(storage, "GameStg/GameData", gameData))
      raw.script = extract_code(gameData, raw.script_protected);

   for (const std::string& entry : storage.entries("GameStg")) {
      const std::string stream = "GameStg/" + entry;
      if (starts_with(entry, "GameItem")) {
         std::string item;
         if (!read_stream(storage, stream, item, kMaxItemBytes) || item.size() < 8)
            continue;
         const uint32_t item_type = le_u32(item.data());
         if (item_type > static_cast<uint32_t>(ItemType::PartGroup))
            continue;
         TableElement element;
         element.type = item_type_category(item_type);
         element.type_name = item_type_name(item_type);
         element.name = extract_item_name(item);
         if (element.name.empty())
            continue;
         raw.elements.push_back(std::move(element));
      } else if (starts_with(entry, "Image")) {
         ++raw.image_count;
      } else if (starts_with(entry, "Sound")) {
         ++raw.sound_count;
      } else if (starts_with(entry, "Collection")) {
         ++raw.collection_count;
      }
   }

   if (raw.name.empty())
      raw.name = std::filesystem::path(path).stem().string();
   raw.ok = true;
   return raw;
}

struct PackArchive::Impl {
   mz_zip_archive zip {};
   bool opened = false;
};

PackArchive::PackArchive(const std::string& path) : impl_(std::make_unique<Impl>())
{
   impl_->opened = mz_zip_reader_init_file(&impl_->zip, path.c_str(), 0) == MZ_TRUE;
}

PackArchive::~PackArchive()
{
   if (impl_ && impl_->opened)
      mz_zip_reader_end(&impl_->zip);
}

bool PackArchive::ok() const
{
   return impl_ && impl_->opened;
}

bool PackArchive::read(const std::string& entry, std::string& out) const
{
   if (!ok())
      return false;
   const int index = mz_zip_reader_locate_file(&impl_->zip, entry.c_str(), nullptr, 0);
   if (index < 0)
      return false;
   size_t size = 0;
   void* data = mz_zip_reader_extract_to_heap(&impl_->zip, static_cast<mz_uint>(index), &size, 0);
   if (data == nullptr)
      return false;
   out.assign(static_cast<const char*>(data), size);
   mz_free(data);
   return true;
}

} // namespace iaassistant
