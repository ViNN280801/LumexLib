// A pipeline of lumex::framing for a made-up text protocol: '#', the payload
// as hex digits, the XOR of those digits as two hex digits, CR. The stages are
// listed from the outside in; encode applies them from the inside out. The
// last section shows noise before a frame: without a start marker it takes
// the frame with it, with `rx_start` the decoder drops it and keeps the frame.
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <system_error>

#include "lumex/core/framing/LumexFraming"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"
#pragma clang diagnostic ignored "-Wnrvo"
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wglobal-constructors"
#endif
namespace fr = lumex::core::framing;
namespace st = lumex::core::framing::stage;
using fr::codec::bytes_t;
using fr::codec::bytes_view_t;

using text_protocol
    = st::pipeline<fr::delimiter::delimiter_codec, st::prefix_char_stage<'#'>,
                   st::checksum_stage<st::xor8, st::ascii_hex_render>,
                   st::ascii_hex_stage>;

int
main ()
{
  std::cout << "=== lumex::framing pipeline ===\n\n";
  text_protocol codec;

  std::cout << "--- 1. Encode a command of two bytes ---\n";
  bytes_t const command = { 0x2A, 0x01 };
  bytes_t frame;
  fr::codec::encode_result_t const result
      = codec.encode (bytes_view_t (command), frame);
  if (!result.has_value ())
    {
      std::cout << "encode failed: " << result.error ().message () << '\n';
      return 1;
    }
  std::string text (frame.begin (), frame.end () - 1);
  std::cout << "on the wire: " << text << "<CR>\n";

  std::cout << "\n--- 2. Decode it back, and a reply with a bad check ---\n";
  std::string const stream = text + "\r#2A0100\r";
  codec.decode (bytes_view_t (bytes_t (stream.begin (), stream.end ())),
                [] (bytes_view_t payload, std::error_code error)
                  {
                    if (error)
                      {
                        std::cout << "dropped: " << error.message () << '\n';
                        return;
                      }
                    std::cout << "payload bytes: " << payload.size ()
                              << ", first 0x" << std::hex << int (payload[0])
                              << std::dec << '\n';
                  });

  std::cout << "\n--- 3. Noise before the frame, without and with rx_start "
               "---\n";
  std::string const noisy = std::string ("~~~") + text + "\r";
  bytes_t const noisy_bytes (noisy.begin (), noisy.end ());
  std::size_t frames[2] = { 0, 0 };
  std::size_t drops[2] = { 0, 0 };
  std::error_code reasons[2];
  fr::delimiter::delimiter_options_t resync_options;
  resync_options.rx_start = bytes_t (1, '#');
  text_protocol plain;
  text_protocol resync (resync_options);
  for (int pass = 0; pass < 2; ++pass)
    {
      std::size_t *const frame_count = &frames[pass];
      std::size_t *const drop_count = &drops[pass];
      std::error_code *const reason = &reasons[pass];
      auto const sink = [frame_count, drop_count,
                         reason] (bytes_view_t, std::error_code error)
        {
          if (error)
            {
              ++*drop_count;
              *reason = error;
            }
          else
            ++*frame_count;
        };
      if (pass == 0)
        plain.decode (bytes_view_t (noisy_bytes), sink);
      else
        resync.decode (bytes_view_t (noisy_bytes), sink);
      std::cout << (pass == 0 ? "without rx_start: " : "with rx_start '#': ")
                << frames[pass] << " frame, " << drops[pass] << " dropped ("
                << reasons[pass].message () << ")\n";
    }
  // Without the marker the noise and the frame are one frame without its
  // start character (bad_header); with it the noise is dropped and counted
  // as noise, and the frame arrives.
  bool const ok = frames[0] == 0 && drops[0] == 1
                  && reasons[0] == fr::codec::framing_errc::bad_header
                  && frames[1] == 1 && drops[1] == 1
                  && reasons[1] == fr::codec::framing_errc::noise;
  return ok ? 0 : 1;
}
