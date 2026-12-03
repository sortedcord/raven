#include "kernel_context.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <linux/input.h>
#include <mutex>
#include <string>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace raven {

namespace {

// The buttons of XINPUT_GAMEPAD.
constexpr uint16_t pad_up = 0x0001, pad_down = 0x0002, pad_left = 0x0004, pad_right = 0x0008, pad_start = 0x0010, pad_back = 0x0020,
	pad_left_thumb = 0x0040, pad_right_thumb = 0x0080, pad_left_shoulder = 0x0100, pad_right_shoulder = 0x0200, pad_guide = 0x0400,
	pad_a = 0x1000, pad_b = 0x2000, pad_x = 0x4000, pad_y = 0x8000;
constexpr uint32_t error_not_connected = 1167;
constexpr size_t slots = 4;

bool has_bit(const uint8_t *bits, unsigned bit) { return (bits[bit / 8] >> (bit % 8)) & 1; }

// A game controller read through the kernel's event interface: its state as XInput reports it, kept current from the events read at each
// call. Two layouts of buttons exist: the standard one of the Linux gamepad drivers (xpad, xpadneo, hid-playstation and the like), and the
// one of Xbox controllers connected by Bluetooth with their first firmware, whose buttons follow one another from BTN_A to BTN_TR2.
struct Pad {
	int fd = -1;
	dev_t device = 0;
	bool consecutive = false, rumble = false;
	int effect = -1;
	uint16_t strong = 0, weak = 0;
	std::array<input_absinfo, ABS_CNT> ranges{};
	std::array<bool, ABS_CNT> axes{};
	uint32_t packet = 0;
	uint16_t buttons = 0;
	uint8_t left_trigger = 0, right_trigger = 0;
	int16_t thumbs[4]{};
	int hat_x = 0, hat_y = 0;
	bool dpad[4]{};

	void close_device()
	{
		if (fd >= 0)
			::close(fd);
		*this = Pad{};
	}
	int16_t stick(unsigned axis, int value, bool inverted) const
	{
		const auto &range = ranges[axis];
		if (range.maximum <= range.minimum)
			return 0;
		const double unit = (double(value) - range.minimum) / (double(range.maximum) - range.minimum) * 2.0 - 1.0;
		const double scaled = std::clamp(inverted ? -unit : unit, -1.0, 1.0);
		return int16_t(std::clamp(long(scaled * 32767.5 - 0.5), -32768L, 32767L));
	}
	uint8_t trigger(unsigned axis, int value) const
	{
		const auto &range = ranges[axis];
		if (range.maximum <= range.minimum)
			return 0;
		return uint8_t(std::clamp(long((double(value) - range.minimum) * 255.0 / (double(range.maximum) - range.minimum) + 0.5), 0L, 255L));
	}
	uint16_t button_of(unsigned code) const
	{
		if (consecutive) {
			switch (code) {
			case BTN_A: return pad_a;
			case BTN_B: return pad_b;
			case BTN_C: return pad_x;
			case BTN_X: return pad_y;
			case BTN_Y: return pad_left_shoulder;
			case BTN_Z: return pad_right_shoulder;
			case BTN_TL: return pad_back;
			case BTN_TR: return pad_start;
			case BTN_TL2: return pad_left_thumb;
			case BTN_TR2: return pad_right_thumb;
			case KEY_MENU: case KEY_HOMEPAGE: case BTN_MODE: return pad_guide;
			}
			return 0;
		}
		switch (code) {
		case BTN_SOUTH: return pad_a;
		case BTN_EAST: return pad_b;
		case BTN_NORTH: return pad_x;
		case BTN_WEST: return pad_y;
		case BTN_TL: return pad_left_shoulder;
		case BTN_TR: return pad_right_shoulder;
		case BTN_SELECT: return pad_back;
		case BTN_START: return pad_start;
		case BTN_MODE: case KEY_HOMEPAGE: return pad_guide;
		case BTN_THUMBL: return pad_left_thumb;
		case BTN_THUMBR: return pad_right_thumb;
		}
		return 0;
	}
	void key(unsigned code, bool down)
	{
		if (code >= BTN_DPAD_UP && code <= BTN_DPAD_RIGHT) {
			dpad[code - BTN_DPAD_UP] = down;
			return;
		}
		// Controllers without analog triggers press them as buttons.
		if (!consecutive && (code == BTN_TL2 || code == BTN_TR2)) {
			const unsigned axis = code == BTN_TL2 ? ABS_Z : ABS_RZ;
			if (!axes[axis] && !axes[code == BTN_TL2 ? ABS_BRAKE : ABS_GAS])
				(code == BTN_TL2 ? left_trigger : right_trigger) = down ? 255 : 0;
			return;
		}
		const uint16_t bit = button_of(code);
		buttons = down ? uint16_t(buttons | bit) : uint16_t(buttons & ~bit);
	}
	void axis(unsigned code, int value)
	{
		switch (code) {
		case ABS_X: thumbs[0] = stick(code, value, false); break;
		case ABS_Y: thumbs[1] = stick(code, value, true); break;
		case ABS_RX: thumbs[2] = stick(code, value, false); break;
		case ABS_RY: thumbs[3] = stick(code, value, true); break;
		case ABS_Z: case ABS_BRAKE: left_trigger = trigger(code, value); break;
		case ABS_RZ: case ABS_GAS: right_trigger = trigger(code, value); break;
		case ABS_HAT0X: hat_x = value; break;
		case ABS_HAT0Y: hat_y = value; break;
		}
	}
	uint16_t all_buttons() const
	{
		uint16_t result = buttons;
		if (hat_y < 0 || dpad[0]) result |= pad_up;
		if (hat_y > 0 || dpad[1]) result |= pad_down;
		if (hat_x < 0 || dpad[2]) result |= pad_left;
		if (hat_x > 0 || dpad[3]) result |= pad_right;
		return result;
	}
	// Reads what happened since the last call. False when the controller is gone.
	bool update()
	{
		input_event events[64];
		bool changed = false;
		for (unsigned batch = 0; batch < 16; ++batch) {
			const ssize_t got = ::read(fd, events, sizeof(events));
			if (got < 0)
				return errno == EAGAIN || errno == EINTR;
			if (got == 0)
				return false;
			for (size_t index = 0; index < size_t(got) / sizeof(input_event); ++index) {
				const auto &event = events[index];
				if (event.type == EV_KEY && event.value != 2) {
					key(event.code, event.value != 0);
					changed = true;
				} else if (event.type == EV_ABS && event.code < ABS_CNT) {
					axis(event.code, event.value);
					changed = true;
				} else if (event.type == EV_SYN && event.code == SYN_DROPPED) {
					resync();
					changed = true;
				}
			}
			if (changed)
				++packet;
			changed = false;
		}
		return true;
	}
	// The whole state again, after the kernel dropped events or when the controller is opened.
	void resync()
	{
		uint8_t keys[KEY_MAX / 8 + 1]{};
		ioctl(fd, EVIOCGKEY(sizeof(keys)), keys);
		buttons = 0;
		std::fill(std::begin(dpad), std::end(dpad), false);
		if (!axes[ABS_Z] && !axes[ABS_BRAKE])
			left_trigger = 0;
		if (!axes[ABS_RZ] && !axes[ABS_GAS])
			right_trigger = 0;
		for (unsigned code = 0; code <= KEY_MAX; ++code)
			if (has_bit(keys, code))
				key(code, true);
		for (unsigned code = 0; code < ABS_CNT; ++code)
			if (axes[code] && ioctl(fd, EVIOCGABS(code), &ranges[code]) == 0)
				axis(code, ranges[code].value);
	}
	bool open_device(const std::string &path, const struct stat &info)
	{
		fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			return false;
		uint8_t keys[KEY_MAX / 8 + 1]{}, absolute[ABS_MAX / 8 + 1]{}, feedback[FF_MAX / 8 + 1]{};
		if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0 || ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(absolute)), absolute) < 0 ||
			!has_bit(keys, BTN_SOUTH) || !has_bit(absolute, ABS_X) || !has_bit(absolute, ABS_Y)) {
			close_device();
			return false;
		}
		device = info.st_rdev;
		for (unsigned code = 0; code < ABS_CNT; ++code)
			axes[code] = has_bit(absolute, code);
		consecutive = has_bit(keys, BTN_C) && has_bit(keys, BTN_Z) && !has_bit(keys, BTN_SELECT) && !has_bit(keys, BTN_START);
		rumble = ioctl(fd, EVIOCGBIT(EV_FF, sizeof(feedback)), feedback) >= 0 && has_bit(feedback, FF_RUMBLE) &&
			(fcntl(fd, F_GETFL) & O_ACCMODE) == O_RDWR;
		resync();
		packet = 1;
		if (std::getenv("RAVEN_TRACE_GAMEPAD")) {
			char name[128] = "?";
			ioctl(fd, EVIOCGNAME(sizeof(name)), name);
			std::fprintf(stderr, "raven: gamepad %s (%s)%s%s\n", path.c_str(), name, consecutive ? ", consecutive buttons" : "",
				rumble ? ", rumble" : "");
		}
		return true;
	}
	bool vibrate(uint16_t strong_motor, uint16_t weak_motor)
	{
		if (!rumble)
			return true;
		if (strong_motor == strong && weak_motor == weak)
			return true;
		strong = strong_motor;
		weak = weak_motor;
		input_event play{};
		play.type = EV_FF;
		if (!strong && !weak) {
			if (effect >= 0) {
				play.code = uint16_t(effect);
				play.value = 0;
				return ::write(fd, &play, sizeof(play)) == sizeof(play);
			}
			return true;
		}
		ff_effect made{};
		made.type = FF_RUMBLE;
		made.id = int16_t(effect);
		made.u.rumble.strong_magnitude = strong;
		made.u.rumble.weak_magnitude = weak;
		// Use the driver's maximum duration; many devices interpret zero as no playback.
		made.replay.length = UINT16_MAX;
		if (ioctl(fd, EVIOCSFF, &made) < 0)
			return false;
		effect = made.id;
		play.code = uint16_t(effect);
		play.value = 1;
		return ::write(fd, &play, sizeof(play)) == sizeof(play);
	}
};

// The controllers in XInput's four slots. A controller keeps its slot while it stays connected; new ones are looked for at most once a
// second, when a call asks for an empty slot.
struct Pads {
	std::mutex lock;
	std::array<Pad, slots> pads;
	std::chrono::steady_clock::time_point scanned{};
	bool enabled = true;
	~Pads() { for (auto &pad : pads) pad.close_device(); }

	void scan()
	{
		const auto now = std::chrono::steady_clock::now();
		if (scanned != std::chrono::steady_clock::time_point{} && now - scanned < std::chrono::seconds(1))
			return;
		scanned = now;
		for (int number = 0; number < 64; ++number) {
			if (std::none_of(pads.begin(), pads.end(), [](const Pad &pad) { return pad.fd < 0; }))
				return;
			const std::string path = "/dev/input/event" + std::to_string(number);
			struct stat info{};
			if (::stat(path.c_str(), &info) != 0 || !S_ISCHR(info.st_mode))
				continue;
			if (std::any_of(pads.begin(), pads.end(), [&](const Pad &pad) { return pad.fd >= 0 && pad.device == info.st_rdev; }))
				continue;
			const auto free = std::find_if(pads.begin(), pads.end(), [](const Pad &pad) { return pad.fd < 0; });
			free->open_device(path, info);
		}
	}
	Pad *at(uint32_t index)
	{
		if (index >= slots)
			return nullptr;
		if (pads[index].fd < 0)
			scan();
		auto &pad = pads[index];
		if (pad.fd < 0)
			return nullptr;
		if (!pad.update()) {
			pad.close_device();
			return nullptr;
		}
		return &pad;
	}
};

}

// Host input access is opt-in. The guest sees controller state through the existing XInput providers, never an evdev descriptor.
bool register_gamepad_service(ApiRegistry &registry)
{
	const char *enabled = std::getenv("RAVEN_GAMEPADS");
	if (!enabled || std::string_view(enabled) != "1")
		return false;
	const auto pads = std::make_shared<Pads>();

	registry.add("XInputGetState", 2, [pads](ApiCall &call) {
		const uint64_t out = call[1];
		if (call.u32(0) >= slots || !out) {
			call.ret(160);
			return;
		}
		std::lock_guard guard(pads->lock);
		Pad *pad = pads->at(call.u32(0));
		if (!pad) {
			call.ret(error_not_connected);
			return;
		}
		uint8_t state[16]{};
		std::memcpy(state, &pad->packet, 4);
		if (pads->enabled) {
			const uint16_t buttons = pad->all_buttons() & ~pad_guide;
			std::memcpy(state + 4, &buttons, 2);
			state[6] = pad->left_trigger;
			state[7] = pad->right_trigger;
			std::memcpy(state + 8, pad->thumbs, 8);
		}
		call.write(out, state);
		call.ret(0);
	});
	registry.add("XInputSetState", 2, [pads](ApiCall &call) {
		if (call.u32(0) >= slots || !call[1]) {
			call.ret(160);
			return;
		}
		const auto motors = call.load<uint32_t>(call[1]);
		std::lock_guard guard(pads->lock);
		Pad *pad = pads->at(call.u32(0));
		if (!pad) {
			call.ret(error_not_connected);
			return;
		}
		if (pads->enabled)
			pad->vibrate(uint16_t(motors), uint16_t(motors >> 16));
		call.ret(0);
	});
	registry.add("XInputEnable", 1, [pads](ApiCall &call) {
		std::lock_guard guard(pads->lock);
		const bool enabled = call.u32(0) != 0;
		if (pads->enabled != enabled) {
			pads->enabled = enabled;
			for (auto &pad : pads->pads)
				if (pad.fd >= 0) {
					++pad.packet;
					if (!enabled)
						pad.vibrate(0, 0);
				}
		}
	});
	registry.add("XInputGetCapabilities", 3, [pads](ApiCall &call) {
		if (call.u32(0) >= slots || call.u32(1) > 1 || !call[2]) {
			call.ret(160);
			return;
		}
		std::lock_guard guard(pads->lock);
		const Pad *pad = pads->at(call.u32(0));
		if (!pad) {
			call.ret(error_not_connected);
			return;
		}
		const uint8_t motor = pad->rumble ? 255 : 0;
		// XINPUT_CAPABILITIES: gamepad type and subtype, vibration flag, gamepad and motor fields.
		const uint8_t caps[20] = {1, 1, uint8_t(pad->rumble ? 1 : 0), 0, 0xff, 0xf3, 0xff, 0xff,
			0xff, 0x7f, 0xff, 0x7f, 0xff, 0x7f, 0xff, 0x7f, motor, motor, motor, motor};
		call.write(call[2], caps);
		call.ret(0);
	});
	return true;
}

}
