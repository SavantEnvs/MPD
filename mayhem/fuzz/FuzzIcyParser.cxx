// libFuzzer harness: MPD's Shoutcast/ICY in-stream metadata parser
// (IcyMetaDataParser), which reads "StreamTitle='...';" blocks interleaved
// with audio data from HTTP radio streams. The first two bytes pick the
// metadata interval (icy-metaint), the third the chunk size; the rest is
// the stream fed through ParseInPlace(), reading tags after each chunk.
#include "tag/IcyMetaDataParser.hxx"
#include "tag/Tag.hxx"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 3)
		return -1;

	const size_t metaint = 1 + ((size_t(data[0]) << 8) | data[1]) % 4096;
	const size_t chunk = 1 + data[2];
	std::vector<std::byte> stream((const std::byte *)data + 3,
				      (const std::byte *)data + size);

	IcyMetaDataParser parser;
	parser.Start(metaint);

	for (size_t pos = 0; pos < stream.size(); pos += chunk) {
		const size_t n = std::min(chunk, stream.size() - pos);
		parser.ParseInPlace({stream.data() + pos, n});
		(void)parser.ReadTag();
	}

	return 0;
}
