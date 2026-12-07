// libFuzzer harness: MPD's own ID3 and APE tag readers over an in-memory
// file, as used when scanning music files: tag_id3_scan() (ID3v2/v1, also
// inside RIFF/AIFF containers), tag_id3_load() + tag_rva2_parse(),
// tag_ape_scan2() and replay_gain_ape_read(). The first input byte selects
// the reader; the rest is the file.
#include "tag/Id3Scan.hxx"
#include "tag/Id3Load.hxx"
#include "tag/Rva2.hxx"
#include "tag/ApeTag.hxx"
#include "tag/ApeReplayGain.hxx"
#include "tag/Handler.hxx"
#include "tag/Builder.hxx"
#include "tag/Tag.hxx"
#include "tag/ReplayGainInfo.hxx"
#include "input/MemoryInputStream.hxx"
#include "thread/Mutex.hxx"

#include <id3tag.h>

#include <cstddef>
#include <cstdint>
#include <span>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 1)
		return -1;

	const unsigned mode = data[0] % 4;
	std::span<const std::byte> body{(const std::byte *)data + 1, size - 1};

	try {
		Mutex mutex;
		MemoryInputStream is{"fuzz.mp3", mutex, body};
		/* each reader takes the stream's mutex itself */
		switch (mode) {
		case 0: {
			TagBuilder builder;
			FullTagHandler handler{builder};
			tag_id3_scan(is, handler);
			(void)builder.Commit();
			break;
		}
		case 1:
			if (auto tag = tag_id3_load(is)) {
				ReplayGainInfo rgi;
				rgi.Clear();
				tag_rva2_parse(tag.get(), rgi);
			}
			break;
		case 2: {
			TagBuilder builder;
			FullTagHandler handler{builder};
			tag_ape_scan2(is, handler);
			(void)builder.Commit();
			break;
		}
		case 3: {
			ReplayGainInfo rgi;
			rgi.Clear();
			replay_gain_ape_read(is, rgi);
			break;
		}
		}
	} catch (...) {
	}
	return 0;
}
