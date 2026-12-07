// libFuzzer harness: MPD's simple-database file loader, db_load_internal()
// (directory/song/tag records of the on-disk "db" file), over an in-memory
// LineReader -- the same shape as upstream test/TestDatabaseLoad.cxx.
#include "db/plugins/simple/DatabaseSave.hxx"
#include "db/plugins/simple/Directory.hxx"
#include "io/LineReader.hxx"

#include <cstddef>
#include <cstdint>
#include <string>

class StringLineReader final : public LineReader {
	std::string buffer;
	std::size_t position = 0;

public:
	explicit StringLineReader(std::string &&_buffer) noexcept
		:buffer(std::move(_buffer)) {}

	char *ReadLine() noexcept override {
		if (position >= buffer.size())
			return nullptr;

		char *line = buffer.data() + position;
		const auto newline = buffer.find('\n', position);
		if (newline == buffer.npos) {
			position = buffer.size();
		} else {
			buffer[newline] = 0;
			position = newline + 1;
		}

		return line;
	}
};

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 1)
		return -1;

	const bool ignore_config_mismatches = data[0] & 1;
	StringLineReader reader{std::string((const char *)data + 1, size - 1)};

	try {
		Directory root{{}, nullptr};
		db_load_internal(reader, root, ignore_config_mismatches);
	} catch (...) {
	}
	return 0;
}
