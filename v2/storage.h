#pragma once
#include "workflow.h"
#include "../fileio.h"
#include <filesystem>

namespace inator {
std::string lowerExtension(const std::string& path);
std::string suffix(const Bytes& file);
void checkExt(const std::string& path, const std::string& ext);
void saveImage(const std::string& dest, const Bytes& file);
void savePair(const std::string& lsk, const std::string& pub, const crypto::Pair& pair);
std::string saveBackupFiles(const std::string& dir, const Backup& data);
void requireDifferent(const std::string& a, const std::string& b);
struct PairPaths { std::string secret, pub; };
PairPaths pairPaths(std::string prefix);
}
