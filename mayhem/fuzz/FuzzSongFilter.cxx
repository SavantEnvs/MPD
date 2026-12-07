// libFuzzer harness: MPD's song filter parser (the FILTER arguments of the
// find/search/count/... protocol commands): SongFilter::Parse() + Optimize()
// + ToExpression(). The input is split on NUL bytes into the argument vector
// a client sends.
#include "song/Filter.hxx"
#include "lib/icu/Init.hxx"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/* ICU (case folding, diacritics stripping) is initialized once at startup, as mpd does in main() */
extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
	IcuInit();
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 1)
		return -1;

	const bool fold_case = data[0] & 1;
	const bool strip_diacritics = data[0] & 2;
	std::string buffer((const char *)data + 1, size - 1);

	std::vector<const char *> args;
	std::size_t start = 0;
	while (start <= buffer.size()) {
		args.push_back(buffer.c_str() + start);
		const auto nul = buffer.find('\0', start);
		if (nul == buffer.npos)
			break;
		start = nul + 1;
	}

	try {
		SongFilter filter;
		filter.Parse({args.data(), args.size()}, fold_case, strip_diacritics);
		filter.Optimize();
		(void)filter.ToExpression();
	} catch (...) {
	}
	return 0;
}
