// libFuzzer harness: MPD playlist plugins (m3u, extm3u, pls, cue, xspf, asx, rss)
// through playlist_list_open_stream(), the entry point MPD uses for playlist
// files and streams. The first input byte selects the URI suffix (which picks
// the plugin); the rest is the playlist content.
#include "playlist/PlaylistRegistry.hxx"
#include "playlist/SongEnumerator.hxx"
#include "song/DetachedSong.hxx"
#include "input/MemoryInputStream.hxx"
#include "input/Ptr.hxx"
#include "config/Data.hxx"
#include "thread/Mutex.hxx"

#include <cstddef>
#include <cstdint>
#include <span>

static const char *const uris[] = {
	"fuzz.m3u", "fuzz.m3u8", "fuzz.pls", "fuzz.cue",
	"fuzz.xspf", "fuzz.asx", "fuzz.rss",
};

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
	static const ConfigData config;
	playlist_list_global_init(config);
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 1)
		return -1;

	const char *uri = uris[data[0] % std::size(uris)];
	std::span<const std::byte> body{(const std::byte *)data + 1, size - 1};

	try {
		Mutex mutex;
		InputStreamPtr is{new MemoryInputStream{uri, mutex, body}};
		auto e = playlist_list_open_stream(std::move(is), uri);
		if (e)
			while (auto song = e->NextSong()) {
				(void)song->GetURI();
				(void)song->GetTag();
			}
	} catch (...) {
	}
	return 0;
}
