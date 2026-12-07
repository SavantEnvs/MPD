// libFuzzer harness: MPD decoder plugins with native container/metadata
// parsing (dsf, dsdiff, flac, oggflac, opus, vorbis, mad). The first input
// byte selects the plugin (and whether a seek is queued); the rest is the
// media file. Each input is first tag-scanned (ScanStream) and then decoded
// (StreamDecode) from memory, as MPD does for files in its music directory.
#include "../../test/decoder/DecoderUtil.hxx"
#include "decoder/plugins/DsfDecoderPlugin.hxx"
#include "decoder/plugins/DsdiffDecoderPlugin.hxx"
#include "decoder/plugins/FlacDecoderPlugin.h"
#include "decoder/plugins/OpusDecoderPlugin.h"
#include "decoder/plugins/VorbisDecoderPlugin.h"
#include "decoder/plugins/MadDecoderPlugin.hxx"
#include "Log.hxx"

#include <cstddef>
#include <cstdint>
#include <span>

struct Entry {
	const DecoderPlugin &plugin;
	const char *uri;
};

static const Entry entries[] = {
	{dsf_decoder_plugin, "fuzz.dsf"},
	{dsdiff_decoder_plugin, "fuzz.dff"},
	{flac_decoder_plugin, "fuzz.flac"},
	{oggflac_decoder_plugin, "fuzz.oga"},
	{opus_decoder_plugin, "fuzz.opus"},
	{vorbis_decoder_plugin, "fuzz.ogg"},
	{mad_decoder_plugin, "fuzz.mp3"},
};

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
	/* plugins are initialized once and stay read-only afterwards */
	for (const auto &e : entries)
		new ScopeDecoderPluginInit(e.plugin);
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 1)
		return -1;

	const auto &e = entries[(data[0] & 0x7f) % std::size(entries)];
	const bool seek = data[0] & 0x80;
	std::span<const std::byte> body{(const std::byte *)data + 1, size - 1};

	try {
		ScanMemoryStream(e.plugin, e.uri, body);
	} catch (...) {
	}

	try {
		CaptureDecoderClient client;
		if (seek)
			client.QueueSeek(SongTime::FromMS(1));
		DecodeMemoryStream(e.plugin, e.uri, body, client);
	} catch (...) {
	}
	return 0;
}
