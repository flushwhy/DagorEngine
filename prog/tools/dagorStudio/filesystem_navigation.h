#pragma once

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace StudioFilesystem
{
namespace fs = std::filesystem;

inline fs::path normalized(const fs::path &path)
{
  fs::path result = fs::absolute(path).lexically_normal();
  while (result != result.root_path() && result.filename().empty())
    result = result.parent_path();
  return result;
}

inline fs::path project_root(const fs::path &root)
{
  return normalized(root);
}

inline fs::path clamp_to_root(const fs::path &candidate, const fs::path &root)
{
  const fs::path safeRoot = project_root(root);
  const fs::path safeCandidate = normalized(candidate);
  auto rootPart = safeRoot.begin();
  auto candidatePart = safeCandidate.begin();
  for (; rootPart != safeRoot.end(); ++rootPart, ++candidatePart)
    if (candidatePart == safeCandidate.end() || *rootPart != *candidatePart)
      return safeRoot;
  return safeCandidate;
}

inline fs::path parent_folder(const fs::path &current, const fs::path &root)
{
  const fs::path safeCurrent = clamp_to_root(current, root);
  if (safeCurrent == project_root(root)) return safeCurrent;
  return clamp_to_root(safeCurrent.parent_path(), root);
}

inline void navigate_to(std::string &current, std::vector<std::string> &history,
                        const fs::path &target, const fs::path &root)
{
  const fs::path safeTarget = clamp_to_root(target, root);
  const fs::path safeCurrent = clamp_to_root(current, root);
  if (safeTarget == safeCurrent) return;
  history.push_back(safeCurrent.string());
  current = safeTarget.string();
}

inline bool navigate_back(std::string &current, std::vector<std::string> &history,
                          const fs::path &root)
{
  while (!history.empty()) {
    const fs::path previous = clamp_to_root(history.back(), root);
    history.pop_back();
    if (previous == normalized(current)) continue;
    current = previous.string();
    return true;
  }
  return false;
}

inline std::vector<fs::path> breadcrumbs(const fs::path &current,
                                         const fs::path &root)
{
  const fs::path safeRoot = project_root(root);
  const fs::path safeCurrent = clamp_to_root(current, safeRoot);
  std::vector<fs::path> result;
  fs::path part;
  for (const auto &component : safeRoot) part /= component;
  result.push_back(safeRoot);
  fs::path cursor = safeRoot;
  auto it = safeCurrent.begin();
  std::advance(it, std::distance(safeRoot.begin(), safeRoot.end()));
  for (; it != safeCurrent.end(); ++it) {
    cursor /= *it;
    result.push_back(cursor);
  }
  return result;
}
} // namespace StudioFilesystem
