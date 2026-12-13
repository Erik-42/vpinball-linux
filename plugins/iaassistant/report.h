// license:GPLv3+
// Markdown report written next to the analysed table.

#pragma once

#include "common.h"

#include <string>

namespace iaassistant {

// Writes "<table name>.md" in the table's folder and returns its path
// (empty when the table path is unusable or the folder is read-only).
std::string write_table_report(const std::string& table_path, const TableAnalysis& analysis,
   const std::string& provider_name, const AIResult& result);

} // namespace iaassistant
