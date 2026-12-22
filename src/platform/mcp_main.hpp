#pragma once
// `d2k --mcp`: the map editor's MCP server for AI assistants (docs/editor-mcp.md).

#include <string>

namespace d2k::platform {

struct Options;

int runMcp(const Options& opt, const std::string& dataDir);
// <prefPath>/editor-link.txt: the running game's live-link port while its "AI assistant" switch is on.
std::string editorLinkFile();

}  // namespace d2k::platform
