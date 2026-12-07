#pragma once
// bela-workstation: RomLoader::findFiles for one folder (the library folder of the Pd object). The plugin's search
// paths do not exist here: findFiles without a folder finds nothing.
#include <algorithm>
#include <string>
#include <vector>
#include <dirent.h>

#include "baseLib/filesystem.h"

namespace synthLib
{
	class RomLoader
	{
	public:
		static std::vector<std::string> findFiles(const std::string&, size_t, size_t) { return {}; }
		static std::vector<std::string> findFiles(const std::string& _path, const std::string& _extension, size_t _minSize,
												  size_t _maxSize)
		{
			std::vector<std::string> files;
			const auto dir = baseLib::filesystem::validatePath(_path);
			DIR* d = opendir(dir.c_str());
			if (!d)
				return files;
			while (dirent* e = readdir(d))
			{
				const std::string n = e->d_name;
				if (n.empty() || n[0] == '.')
					continue;
				if (!_extension.empty() && (n.size() < _extension.size() ||
											n.compare(n.size() - _extension.size(), _extension.size(), _extension) != 0))
					continue;
				const auto size = baseLib::filesystem::getFileSize(dir + n);
				if (size >= _minSize && size <= _maxSize)
					files.push_back(dir + n);
			}
			closedir(d);
			std::sort(files.begin(), files.end());
			return files;
		}
	};
} // namespace synthLib
