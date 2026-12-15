#pragma once
#include <string>

// Only the original signature diagnostic remains available to the test channel.
// World of Cooperation never uses this key to authorize installation.
namespace Updater {
bool VerifySignature(const std::string&,const std::string&);
}
