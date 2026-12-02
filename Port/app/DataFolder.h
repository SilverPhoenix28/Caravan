// The data folder switch that happens before the client's global constructors
// (see DataFolder.cpp).
#pragma once

#include <string>

namespace port::app {

// Recorded by the early initializer.
void SetDataFolderResult(const std::string& folder, const std::string& error);

// True when a folder was requested but could not be entered.
bool DataFolderFailed(std::string& folder, std::string& error);

}  // namespace port::app
