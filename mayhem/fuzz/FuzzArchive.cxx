// libFuzzer harness: MPD's archive plugins (zzip, iso9660, bzip2), as used for
// archives found in the music directory: archive_file_open(), Visit() every
// entry, then OpenStream() each entry and read it. The first input byte picks
// the plugin; the rest is written to a scratch file under $TMPDIR (the plugins
// open a path), removed afterwards.
#include "archive/ArchiveList.hxx"
#include "archive/ArchivePlugin.hxx"
#include "archive/ArchiveFile.hxx"
#include "archive/ArchiveVisitor.hxx"
#include "config/Data.hxx"
#include "input/InputStream.hxx"
#include "input/Ptr.hxx"
#include "fs/Path.hxx"
#include "thread/Mutex.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <unistd.h>

static const char *const plugins[] = {"zzip", "iso", "bz2"};
static const char *const suffixes[] = {".zip", ".iso", ".bz2"};

class CollectVisitor final : public ArchiveVisitor {
public:
	std::vector<std::string> entries;

	void VisitArchiveEntry(const char *path_utf8) override {
		if (entries.size() < 64)
			entries.emplace_back(path_utf8);
	}
};

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
	static const ConfigData config;
	archive_plugin_init_all(config);
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 1)
		return -1;

	const unsigned i = data[0] % std::size(plugins);
	const ArchivePlugin *plugin = archive_plugin_from_name(plugins[i]);
	if (plugin == nullptr)
		return -1;

	const char *tmpdir = getenv("TMPDIR");
	std::string path = std::string(tmpdir != nullptr && *tmpdir ? tmpdir : "/tmp")
		+ "/mpdarcXXXXXX" + suffixes[i];
	int fd = mkstemps(path.data(), (int)strlen(suffixes[i]));
	if (fd < 0)
		return 0;

	for (size_t done = 1; done < size;) {
		ssize_t n = write(fd, data + done, size - done);
		if (n <= 0)
			break;
		done += size_t(n);
	}
	close(fd);

	try {
		auto file = archive_file_open(plugin, Path::FromFS(path.c_str()));
		CollectVisitor visitor;
		file->Visit(visitor);

		for (const auto &entry : visitor.entries) {
			try {
				Mutex mutex;
				auto is = file->OpenStream(entry.c_str(), mutex);
				std::byte buffer[4096];
				for (unsigned j = 0; j < 64 && !is->LockIsEOF(); ++j)
					if (is->LockRead(buffer) == 0)
						break;
			} catch (...) {
			}
		}
	} catch (...) {
	}

	unlink(path.c_str());
	return 0;
}
