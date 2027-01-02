// nx2_gameshare: GameShare hosting (Nintendo Switch 2) shared by the NX ports.
// SPDX-License-Identifier: MIT
//
// Up to three other Nintendo Switch or Switch 2 consoles join a local GameShare session (libounce's gameshare/stpl host
// API, the system matchmaking applet) and play the game with this console: each sees the game, hears it, and its
// controller, touch screen and six-axis sensor drive one player, who rumbles it. kaiHEN must run inside a game that
// supports GameShare.
//
// A port:
// - asks for a session from its launcher's handoff (nx2GameShareConfigure),
// - calls nx2GameShareBegin once its renderer exists and before the game starts. With a renderer that can present to
//   a second window (drako3d, or NVK with mesa-nx 82fafacaf5e's named-display windows) the session has separate
//   views: each guest's display ("player1" to "player3") gets a window of its own (nx2GameShareGuestWindow), the
//   renderer presents that guest's picture there, and its audio goes through nx2GameShareWriteGuestAudio. Otherwise
//   (OpenGL) the guests mirror this console's screen and sound,
// - calls nx2GameShareUpdate once per frame,
// - reads a guest with nx2GameShareGetGuestInput / nx2GameShareGetGuestButtons and rumbles it with
//   nx2GameShareSetGuestRumble,
// - calls nx2GameShareEnd once the game has stopped and its renderer has destroyed what it made on the guests'
//   windows.
// A guest is the number of its slot in the session, from 0.
// Compiled only for the Switch 2 build (__SWITCH2__).
#pragma once

#if defined(__SWITCH2__)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The most guests of a session
#define NX2_GAMESHARE_MAX_GUESTS 3

// A guest's screen, and its touch screen's range
#define NX2_GAMESHARE_GUEST_WIDTH 1280
#define NX2_GAMESHARE_GUEST_HEIGHT 720

typedef enum {
	Nx2GameShare_Started,
	Nx2GameShare_Cancelled, // matchmaking cancelled (also by HOME or B in the applet): back to the launcher
	Nx2GameShare_Failed,
} Nx2GameShareResult;

// A guest's latest sample
typedef struct {
	uint64_t buttons; // HidNpadButton_* bits of the guest's controllers, merged
	int32_t stick[4]; // left x/y, right x/y (HidAnalogStickState range)
	bool touch_down;  // a touch in NX2_GAMESHARE_GUEST_WIDTH x NX2_GAMESHARE_GUEST_HEIGHT
	int32_t touch_x;
	int32_t touch_y;
	bool handheld;   // the guest plays on its console in handheld mode (its six-axis sensor is the console's)
	bool has_motion; // the six-axis sensor of the guest's controller, in HidSixAxisSensorState units
	uint64_t motion_sampling;
	float gyro[3];
	float accel[3];
} Nx2GameShareInput;

// The launcher asked for this game to run with GameShare; swap_roles: the first guest takes this console's player
void nx2GameShareConfigure(bool requested, bool swap_roles);
bool nx2GameShareRequested(void);
// Off: the guest is the other player (player 2). On: the guest is player 1 and this console's controllers move to
// the next players.
bool nx2GameShareSwapRoles(void);
// During a session (the quick menu); the port then reassigns its players
void nx2GameShareSetSwapRoles(bool swap_roles);

// The renderer's screens on the guests' windows. open makes what the renderer presents to one guest with (a swapchain
// on window, an NWindow*) and returns false, leaving nothing on the window, when it cannot; close destroys them all.
// Both run on the thread that calls nx2GameShareBegin, nx2GameShareCloseScreen or nx2GameShareEnd, while the renderer
// does not present.
typedef struct {
	bool (*open)(int guest, void* window, int width, int height, void* user);
	void (*close)(void* user);
	void* user;
} Nx2GameShareScreen;

// max_guests: how many consoles can join, 1 to NX2_GAMESHARE_MAX_GUESTS. screen: the renderer presents to the guests'
// windows, and the session has separate views; NULL: the guests mirror this console. Opens the windows of max_guests
// guests and the renderer's screens on them (before matchmaking, as the service expects), or of fewer guests when one
// can't be opened, shows the matchmaking applet (blocking until guests join or it is cancelled) and starts streaming.
// On failure, error holds the reason.
Nx2GameShareResult nx2GameShareBegin(int max_guests, const Nx2GameShareScreen* screen, char* error, size_t error_size);
// Once per frame: the guests' connection state
void nx2GameShareUpdate(void);
// Destroys the renderer's screens on the guests' windows (once; nx2GameShareEnd does it too): call it before the
// renderer goes if that happens before nx2GameShareEnd
void nx2GameShareCloseScreen(void);
// Ends the session and closes the guests' windows
void nx2GameShareEnd(void);
// From a successful nx2GameShareBegin until nx2GameShareEnd
bool nx2GameShareActive(void);
// A session with separate views: the guests' windows exist
bool nx2GameShareSeparateActive(void);
// A guest's window (an NWindow*) while a session with separate views runs, else NULL
void* nx2GameShareGuestWindow(int guest);
// The guest was connected at the last nx2GameShareUpdate
bool nx2GameShareGuestConnected(int guest);

// A guest's audio in a session with separate views: 48 kHz interleaved stereo s16 frames. What the guest's queue
// has no room for is dropped. Cheap and ignored otherwise.
void nx2GameShareWriteGuestAudio(int guest, const int16_t* frames, uint32_t frame_count);
// The same for stereo s16 at another sample rate (converted to 48 kHz, one caller thread at a time)
void nx2GameShareWriteGuestAudioRate(int guest, const int16_t* frames, uint32_t frame_count, uint32_t sample_rate);

// A guest's controller, touch screen and six-axis sensor; false while no sample of it is available (while the
// service writes one, the last sample is returned)
bool nx2GameShareGetGuestInput(int guest, Nx2GameShareInput* out);
// A guest's buttons alone (for a quick menu, which reads them whatever the game reads)
uint64_t nx2GameShareGetGuestButtons(int guest);
// Rumbles a guest's controller: low and high frequency motors, 0 to 1
void nx2GameShareSetGuestRumble(int guest, float low, float high);

#ifdef __cplusplus
}
#endif

#endif // __SWITCH2__
