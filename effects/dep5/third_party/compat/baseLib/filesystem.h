#pragma once
// bela-workstation: the few baseLib::filesystem functions the DEP-5 and RE-3 ROM loaders use, in plain POSIX
// (Gearmulator's baseLib/filesystem.cpp brings the plugin's platform layer along).
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>

namespace baseLib::filesystem
{
	inline std::string validatePath(std::string _path)
	{
		if (!_path.empty() && _path.back() != '/')
			_path += '/';
		return _path;
	}
	inline bool isDirectory(const std::string& _path)
	{
		struct stat s{};
		return stat(_path.c_str(), &s) == 0 && S_ISDIR(s.st_mode);
	}
	inline bool exists(const std::string& _path)
	{
		struct stat s{};
		return stat(_path.c_str(), &s) == 0;
	}
	inline size_t getFileSize(const std::string& _path)
	{
		struct stat s{};
		return stat(_path.c_str(), &s) == 0 && S_ISREG(s.st_mode) ? size_t(s.st_size) : 0;
	}
	inline std::string getFilenameWithoutPath(const std::string& _name)
	{
		const auto k = _name.find_last_of("/\\");
		return k == std::string::npos ? _name : _name.substr(k + 1);
	}
	inline std::string getPath(const std::string& _name)
	{
		const auto k = _name.find_last_of("/\\");
		return k == std::string::npos ? std::string() : _name.substr(0, k + 1);
	}
	inline bool readFile(std::vector<uint8_t>& _data, const std::string& _name)
	{
		_data.clear();
		FILE* f = std::fopen(_name.c_str(), "rb");
		if (!f)
			return false;
		std::fseek(f, 0, SEEK_END);
		const long n = std::ftell(f);
		std::fseek(f, 0, SEEK_SET);
		if (n > 0)
		{
			_data.resize(size_t(n));
			if (std::fread(_data.data(), 1, _data.size(), f) != _data.size())
				_data.clear();
		}
		std::fclose(f);
		return n > 0 && !_data.empty();
	}
	template<typename T> bool readFile(T& _data, const std::string& _name)
	{
		std::vector<uint8_t> v;
		if (!readFile(v, _name))
			return false;
		_data.assign(v.begin(), v.end());
		return true;
	}
	struct FoundFile
	{
		std::string path;
		size_t size = 0;
	};
} // namespace baseLib::filesystem
