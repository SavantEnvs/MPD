// libFuzzer harness: MPD's configuration file parser, ReadConfigFile()
// (settings, { } blocks, quoting/escapes, include directives) followed by
// Migrate(), as mpd does at startup. The input is written to a scratch file
// under $TMPDIR (ReadConfigFile takes a path) which is removed afterwards.
#include "config/Data.hxx"
#include "config/File.hxx"
#include "config/Migrate.hxx"
#include "fs/Path.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include <unistd.h>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	const char *tmpdir = getenv("TMPDIR");
	std::string path = std::string(tmpdir != nullptr && *tmpdir ? tmpdir : "/tmp") + "/mpdconfXXXXXX";
	int fd = mkstemp(path.data());
	if (fd < 0)
		return 0;

	for (size_t done = 0; done < size;) {
		ssize_t n = write(fd, data + done, size - done);
		if (n <= 0)
			break;
		done += size_t(n);
	}
	close(fd);

	try {
		ConfigData config;
		ReadConfigFile(config, Path::FromFS(path.c_str()));
		Migrate(config);
	} catch (...) {
	}

	unlink(path.c_str());
	return 0;
}
