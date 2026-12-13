// license:GPLv3+
// IA Assistant — read real table content (.vpx OLE container, .vpz pack archive)

#pragma once

#include "common.h"

#include <memory>
#include <string>
#include <vector>

namespace iaassistant {

// ItemTypeEnum values, as stored in .vpx files (mirrors src/core/ieditable.h).
enum class ItemType : uint32_t {
   Surface = 0,
   Flipper = 1,
   Timer = 2,
   Plunger = 3,
   Textbox = 4,
   Bumper = 5,
   Trigger = 6,
   Light = 7,
   Kicker = 8,
   Decal = 9,
   Gate = 10,
   Spinner = 11,
   Ramp = 12,
   Table = 13,
   LightCenter = 14,
   DragPoint = 15,
   Collection = 16,
   DispReel = 17,
   LightSeq = 18,
   Primitive = 19,
   Flasher = 20,
   Rubber = 21,
   HitTarget = 22,
   Ball = 23,
   PartGroup = 24,
};

struct RawTable {
   bool ok = false;
   std::string error;
   std::string format;
   int load_version = 0;
   std::string name;
   std::string version;
   std::string author;
   std::string description;
   bool script_protected = false;
   std::string script;
   std::vector<TableElement> elements;
   int image_count = 0;
   int sound_count = 0;
   int collection_count = 0;
};

// True when the file starts with a signature we know how to read.
bool is_ole_container(const std::string& path);
bool is_zip_archive(const std::string& path);

// Reads a .vpx / .vpt table (OLE structured storage): metadata, script, items.
RawTable read_ole_table(const std::string& path);

// Minimal zip reader used for .vpz packs.
class PackArchive
{
public:
   explicit PackArchive(const std::string& path);
   ~PackArchive();
   PackArchive(const PackArchive&) = delete;
   PackArchive& operator=(const PackArchive&) = delete;

   bool ok() const;
   bool read(const std::string& entry, std::string& out) const;

private:
   struct Impl;
   std::unique_ptr<Impl> impl_;
};

// Human readable name of an item type ("Bumper", "Ramp", …).
std::string item_type_name(uint32_t item_type);

// Maps a stored item type to the coarse category used by prompts.
TableElement::Type item_type_category(uint32_t item_type);

// Maps a VPZ "$type" string ("bumper", "wall", …) to the coarse category.
TableElement::Type part_type_category(const std::string& type);

// Canonical display name for a VPZ "$type" string ("hittarget" → "Target").
std::string part_type_name(const std::string& type);

} // namespace iaassistant
