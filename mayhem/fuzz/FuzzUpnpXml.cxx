// libFuzzer harness: MPD's parsers for UPnP XML received from media servers on
// the LAN (upnp database plugin):
//   0: UPnPDevice::Parse() of a device description (with URL resolution via
//      uri_apply_base), then a ContentDirectoryService for every service;
//   1: UPnPDirContent::Parse() of a DIDL-Lite Browse/Search response.
// The first input byte picks the parser; for 0 the next line is the
// description URL.
#include "lib/upnp/Device.hxx"
#include "lib/upnp/ContentDirectoryService.hxx"
#include "db/plugins/upnp/Directory.hxx"
#include "db/plugins/upnp/Object.hxx"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 1)
		return -1;

	const unsigned mode = data[0] & 1;
	std::string_view body{(const char *)data + 1, size - 1};

	try {
		if (mode == 0) {
			std::string_view url;
			const auto nl = body.find('\n');
			if (nl != body.npos) {
				url = body.substr(0, nl);
				body = body.substr(nl + 1);
			}

			UPnPDevice device;
			device.Parse(url, body);
			for (const auto &service : device.services)
				ContentDirectoryService cds{device, service};
		} else {
			UPnPDirContent content;
			content.Parse(body);
		}
	} catch (...) {
	}
	return 0;
}
