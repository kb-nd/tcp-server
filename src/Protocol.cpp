// ===========================================================================
//  Protocol.cpp  —  Szöveges parancsértelmező
// ===========================================================================
#include "Protocol.h"

#include <sstream>
#include <vector>

namespace Protocol {

std::string ok(const std::string& payload) {
    if (payload.empty()) return "OK\n";
    return "OK " + payload + "\n";
}

std::string err(const std::string& message) {
    return "ERR " + message + "\n";
}

Request parse(const std::string& raw) {
    Request req;
    std::istringstream iss(raw);
    std::string line;
    bool first = true;
    while (std::getline(iss, line)) {
        // A getline lehagyja az LF-et; a CR-t is eltávolítjuk.
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (first) {
            std::istringstream ls(line);
            ls >> req.command; // az első token a parancs
            std::string arg;
            while (ls >> arg) req.args.push_back(arg);
            first = false;
        } else if (!line.empty()) {
            // További sorok: további argumentumként (pl. több soros adat)
            req.args.push_back(line);
        }
    }
    return req;
}

bool expectArgs(const Request& req, size_t count, std::string& outError) {
    if (req.args.size() < count) {
        outError = "hiányzó argumentum (várt: " + std::to_string(count) +
                   ", kapott: " + std::to_string(req.args.size()) + ")";
        return false;
    }
    return true;
}

} // namespace Protocol
