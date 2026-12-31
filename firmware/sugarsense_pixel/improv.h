// Improv Wi-Fi over the USB cable: how the install page in the browser gives
// this clock its network right after it wrote the firmware, so that nobody
// types a password on three buttons (https://www.improv-wifi.com/serial/).
// Pure: bytes in, packets out, no Arduino, tested on a computer.
//
// One packet, both ways:
//   "IMPROV" 0x01 <type> <length> <data ...> <sum of everything before> '\n'
#ifndef SS_IMPROV_H
#define SS_IMPROV_H

#include <stdint.h>
#include <string.h>

namespace improv {

enum Type : uint8_t { T_STATE = 1, T_ERROR = 2, T_RPC = 3, T_RESULT = 4 };
enum State : uint8_t { S_READY = 2, S_JOINING = 3, S_ONLINE = 4 };
enum Error : uint8_t { E_NONE = 0, E_BAD_PACKET = 1, E_UNKNOWN_COMMAND = 2, E_CANNOT_JOIN = 3 };
enum Command : uint8_t { C_NONE = 0, C_WIFI = 1, C_STATE = 2, C_INFO = 3, C_SCAN = 4 };

// Whether a request takes back the error the browser was last told. Its window
// shows an error until it is taken back, and asks for the networks right after a
// join that failed: taken back at that question, "Unable to connect" was gone
// before anyone could read it, and a mistyped password looked like nothing at
// all. So only a new try takes that one back; an error about a packet goes with
// the next packet that is understood.
static inline bool clearsError(Command command, Error said) {
  return said != E_NONE && (said != E_CANNOT_JOIN || command == C_WIFI);
}

static const size_t MAX_PACKET = 9 + 255 + 2;

// Builds a packet into `out` (MAX_PACKET bytes); returns its length.
static inline size_t packet(uint8_t *out, Type type, const uint8_t *data, uint8_t len) {
  memcpy(out, "IMPROV\x01", 7);
  out[7] = type;
  out[8] = len;
  if (len) memcpy(out + 9, data, len);
  uint8_t sum = 0;
  for (size_t i = 0; i < (size_t)9 + len; i++) sum = (uint8_t)(sum + out[i]);
  out[9 + len] = sum;
  out[10 + len] = '\n';
  return (size_t)11 + len;
}

// The answer to a command: its number, then strings. Strings past the room of
// one packet are left out whole, never cut.
static inline size_t result(uint8_t *out, Command command, const char *const *strings, int count) {
  uint8_t data[255];
  size_t n = 2;
  for (int i = 0; i < count; i++) {
    const size_t len = strlen(strings[i]);
    if (len > 252 || n + 1 + len > sizeof(data)) break;
    data[n++] = (uint8_t)len;
    memcpy(data + n, strings[i], len);
    n += len;
  }
  data[0] = command;
  data[1] = (uint8_t)(n - 2);
  return packet(out, T_RESULT, data, (uint8_t)n);
}

struct Request {
  Command command;
  char ssid[33];
  char password[65];
};

enum Heard { H_TEXT, H_MORE, H_REQUEST, H_ERROR };

// Feeds one byte. H_TEXT = this byte (and any held before it) is not part of a
// packet; H_MORE = inside a packet; H_REQUEST = `req` is a whole command;
// H_ERROR = a packet that makes no sense, `error` says which kind.
struct Reader {
  uint8_t buf[MAX_PACKET];
  size_t n = 0;
  Error error = E_NONE;

  Heard feed(uint8_t b, Request &req) {
    static const uint8_t HEAD[7] = {'I', 'M', 'P', 'R', 'O', 'V', 1};
    if (n < 7 && b != HEAD[n]) {
      n = b == HEAD[0] ? 1 : 0;
      if (n) buf[0] = b;
      return n ? H_MORE : H_TEXT;
    }
    buf[n++] = b;
    if (n < 9 || n < (size_t)10 + buf[8]) return H_MORE;
    const uint8_t len = buf[8];
    n = 0;
    uint8_t sum = 0;
    for (size_t i = 0; i < (size_t)9 + len; i++) sum = (uint8_t)(sum + buf[i]);
    if (sum != buf[9 + len] || buf[7] != T_RPC || len < 2 || buf[10] != len - 2) return fail(E_BAD_PACKET);
    memset(&req, 0, sizeof(req));
    const uint8_t command = buf[9];
    if (command < C_WIFI || command > C_SCAN) return fail(E_UNKNOWN_COMMAND);
    if (command == C_WIFI && !wifi(buf + 11, (size_t)len - 2, req)) return fail(E_BAD_PACKET);
    req.command = (Command)command;
    return H_REQUEST;
  }

 private:
  Heard fail(Error e) {
    error = e;
    return H_ERROR;
  }
  // <length> network name <length> password
  static bool wifi(const uint8_t *d, size_t len, Request &req) {
    if (len < 2) return false;
    const size_t s = d[0];
    if (s == 0 || s > 32 || 1 + s + 1 > len) return false;
    const size_t p = d[1 + s];
    if (p > 64 || 2 + s + p != len) return false;
    if (memchr(d + 1, 0, s) || memchr(d + 2 + s, 0, p)) return false;
    memcpy(req.ssid, d + 1, s);
    memcpy(req.password, d + 2 + s, p);
    return true;
  }
};

}  // namespace improv

#endif
