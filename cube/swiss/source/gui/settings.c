#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <gccore.h>
#include <ogc/exi.h>
#include <ogc/machine/processor.h>
#include "deviceHandler.h"
#include "FrameBufferMagic.h"
#include "IPLFontWrite.h"
#include "swiss.h"
#include "main.h"
#include "info.h"
#include "config.h"
#include "settings.h"
#include "exi.h"
#include "bba.h"
#include "sram.h"
#include "rt4k.h"

#define page_x_ofs_key (30)
#define page_x_ofs_val (390)
#define page_y_line (25)
#define page_nav_y (390)
#define page_saveexit_y (425)
#define label_size (0.75f)

ConfigEntry tempConfig;
SwissSettings tempSettings;
char *enableUSBGeckoStr[] = {"No", "Slot A", "Slot B", "Serial Port 2"};
char *simulatedMemSizeStr[] = {"None", "16 MiB", "24 MiB", "32 MiB", "48 MiB", "64 MiB"};
char *uiVModeStr[] = {"Auto", "480i", "480sf", "240p", "480p", "576i", "576sf", "288p", "576p"};
char *gameVModeStr[] = {"Auto", "480i", "480sf", "240p", "960i", "480p", "1080i60", "540p60", "576i", "576sf", "288p", "1152i", "576p", "1080i50", "540p50"};
char *forceHScaleStr[] = {"Auto", "1:1", "11:10", "9:8", "640px", "656px", "672px", "704px", "720px"};
char *forceVFilterStr[] = {"Auto", "0", "1", "2"};
char *forceVJitterStr[] = {"Auto", "On", "Off", "TAA"};
char *fixPixelCenterStr[] = {"No", "1/24", "1/12"};
char *forceWidescreenStr[] = {"No", "3D", "2D+3D"};
char *forcePollRateStr[] = {"No", "VSync", "1000Hz", "500Hz", "350Hz", "300Hz", "250Hz", "200Hz", "150Hz", "150Hz", "120Hz", "120Hz", "100Hz"};
char *invertCStickStr[] = {"No", "X", "Y", "X&Y"};
char *swapCStickStr[] = {"No", "X", "Y", "X&Y"};
char *sramSoundStr[] = {"Mono", "Stereo", "Dolby Surround", "Dolby Pro Logic II", "DTS Digital Surround"};
char *configAudioBufferStr[] = {"Off", "Auto", "On"};
char *disableMCPGameIDStr[] = {"No", "Slot A", "Slot B", "Slot A&B"};
char *disableVideoPatchesStr[] = {"None", "Game", "All"};
char *forceDTVStatusStr[] = {"No", "Yes", "Region Switch"};
char *emulateAudioStreamStr[] = {"Off", "Auto", "On"};
char *emulateReadSpeedStr[] = {"No", "Yes", "Wii"};
char *disableMemoryCardStr[] = {"No", "Slot A", "Slot B"};
char *sramLanguageStr[] = {"English", "German", "French", "Spanish", "Italian", "Dutch", "Japanese", "English (US)", "Default"};
char *sramVideoStr[] = {"NTSC", "PAL", "PAL-M"};
char *igrTypeStr[] = {"Disabled", "Reboot", "Apploader"};
char *aveCompatStr[] = {"AVE N-DOL", "AVE P-DOL", "CMPV-DOL", "GCDigital", "GCVideo", "AVE-RVL"};
char *fileBrowserTypeStr[] = {"Standard", "Fullwidth", "Carousel"};
char *bs2BootStr[] = {"No", "Yes", "Sound 1", "Sound 2"};
char *recentListLevelStr[] = {"Off", "Lazy", "On"};

const int simulatedMemSizeInt[] = {
	0,
	16 << 20,
	24 << 20,
	32 << 20,
	48 << 20,
	64 << 20
};

static char *tooltips_global[PAGE_GLOBAL_MAX+1] = {
	[SET_SYS_BOOTMODE] = "System Boot Mode:\n\n"
		"Sets development or production mode on development hardware.\n"
		"On retail hardware with GC Loader or PicoLoader, the default\n"
		"skips the GameCube logo screen.",
	[SET_SYS_SOUND] = "System Sound:\n\n"
		"Sets the default audio output type used by most games",
	[SET_SYS_VIDEO] = "System Video:\n\n"
		"Intended to select between NTSC and PAL-M on DOL-002(BRA)",
	[SET_SCREEN_POS] = "Screen Position:\n\n"
		"Adjusts the horizontal screen position in games",
	[SET_SYS_LANG] = "System Language:\n\n"
		"System language used in games, primarily multi-5 PAL games",
	[SET_SYS_TIMEZONE] = "System Time Zone:\n\n"
		"Daylight Saving Time adjustments are observed by libogc2\n"
		"applications while they're running. Others see a static offset.\n\n"
		"The \223Etc/Unknown\224 time zone allow for date/time adjustments\n"
		"outside of Swiss.",
	[SET_CONFIG_DEV] = "Configuration Device:\n\n"
		"The device that Swiss will use to load and save settings from.\n"
		"This setting is stored in SRAM and will remain on reboot.",
	[SET_APPS_VIDEOMODE] = "Apps Video Mode:\n\n"
		"Applicable to libogc2 applications and very loosely so to libOGC.",
	[SET_RT4K_OPTIM] = "RetroTINK-4K HDMI Input:\n\n"
		"For GCDigital compatibility mode:\n"
		" Requires FX-Framework firmware version 3.9.46.178 or later\n"
		" and RetroTINK-4K firmware version 1.9.4 or later, and using\n"
		" DV1-Direct mode.\n\n"
		"For GCVideo compatibility mode:\n"
		" Requires GCVideo-DVI firmware version 3.0 or later.",
	[SET_DISABLE_RECALIB] = "Disable Controller Recalibration:\n\n"
		"Avoids problems with non-compliant GameCube Controller\n"
		"implementations.",
	[SET_ENABLE_USBGECKO] = "Enable USB Gecko:\n\n"
		"If a USB Gecko is present, messages output to the debug UART\n"
		"will be redirected. When the USB host isn't actively reading from\n"
		"the USB Gecko, it may cause the system to hang.\n\n"
		"wiiload is also made available for iterative development.",
	[SET_WAIT_USBGECKO] = "Wait for USB Gecko:\n\n"
		"Wait for the transmit buffer to be read by the USB host when full."
};

static char *tooltips_hardware[PAGE_HARDWARE_MAX+1] = {
	[SET_INIT_DRIVE] = "Init DVD Drive at startup:\n\n"
		"Disabled - Leave it as-is (default)\n"
		"Enabled - Deassert reset signal when Swiss starts\n\n"
		"This is necessary for the eject button to function on the\n"
		"Panasonic Q when Swiss is used as IPL replacement.",
	[SET_STOP_MOTOR] = "Stop DVD Drive motor:\n\n"
		"Disabled - Leave it as-is (default)\n"
		"Enabled - Stop the disc from spinning when Swiss starts\n\n"
		"This option is mostly for users booting from game save exploits\n"
		"where the disc will already be spinning.",
	[SET_AUDIO_BUFFER] = "Configure Audio Buffer:\n\n"
		"Off - Disable audio streaming\n"
		"Auto - Enable audio streaming if the disc is known to use it\n"
		"On - Enable audio streaming if the disc asks for it (default)\n\n"
		"The audio buffer consumes a large portion of the GameCube\n"
		"disc drive's read-ahead cache, lengthening load times.",
	[SET_EXI_SPEED] = "SD/IDE-EXI Speed:\n\n"
		"The clock speed to try using on the EXI bus for SD cards and\n"
		"IDE-EXI devices. 27 MHz may not work with some SD cards or\n"
		"SD card adapters.",
	[SET_W5500_SPEED] = "WIZnet W5500 Speed:\n\n"
		"The clock speed to try using on the EXI bus for the ETH2SP1.\n"
		"27 MHz may not be stable on certain hardware.\n\n"
		"Requires a restart to take effect.",
	[SET_AVE_COMPAT] = "AVE Compatibility:\n\n"
		"Sets the compatibility mode for the used audio/video encoder.\n\n"
		"AVE N-DOL - Output PAL as NTSC 50\n"
		"AVE P-DOL - Disable progressive scan mode\n"
		"CMPV-DOL - Enable 1080i & 540p\n"
		"GCDigital - Apply input filtering in OSD\n"
		"GCVideo - Apply general workarounds for GCVideo (default)\n"
		"AVE-RVL - Support 960i & 1152i without WiiVideo",
	[SET_FORCE_DTVSTATUS] = "Force DTV Status:\n\n"
		"Disabled - Use detect signal from the Digital AV Out (default)\n"
		"Enabled - Force detection in the case of a hardware fault\n"
		"Region Switch - Ease transition between SD/ED TV setups",
	[SET_SIMMEMSIZE] = "Simulated MRAM Size:\n\n"
		"Limits the amount of memory available on development hardware.",
	[SET_TAU_CALIB] = "CPU Temperature Calibration:\n\n"
		"On a cold boot, adjust this value so that the CPU temperature\n"
		"reading in the title bar is around room temperature.\n\n"
		"There is no factory calibration."
};

static char *tooltips_interface[PAGE_INTERFACE_MAX+1] = {
	[SET_FILEBROWSER_TYPE] = "File Browser Type:\n\n"
		"Standard - Displays files with minimal detail. (default)\n\n"
		"Fullwidth - Displays files across the entire screen while hiding\n"
		"side information panels.\n\n"
		"Carousel - Suited towards Game/DOL only use, consider combining\n"
		"this option with the \223File Management\224 setting turned off and\n"
		"\223Hide unknown file types\224 turned on for a better experience.",
	[SET_APPSBROWSER_TYPE] = "File Browser Type for apps:\n\n"
		"Applicable to the /apps directory.",
	[SET_GAMEBROWSER_TYPE] = "File Browser Type for games:\n\n"
		"Applicable to the /games directory.",
	[SET_FILE_MGMT] = "File Management:\n\n"
		"When enabled, pressing Z on an entry in the file browser will\n"
		"allow it to be managed.",
	[SET_RECENT_LIST] = "Recent List:\n\n"
		"(On) - Press Start while browsing to show a recent list.\n"
		"(Lazy) - Same as On but list updates only for new entries.\n"
		"(Off) - Recent list is completely disabled.\n\n"
		"The lazy/off options exist to minimise SD card writes.",
	[SET_HIDE_UNK] = "Hide unknown file types:\n\n"
		"Disabled - Show all files (default)\n"
		"Enabled - Hide unknown file types from being displayed\n\n"
		"Known file types are:\n"
		" GameCube Executables (.bin/.dol/.elf)\n"
		" Disc images (.gcm/.iso/.nkit.iso/.tgc)\n"
		" MP3 Music (.mp3)\n"
		" WASP/WKF Flash files (.fzn)\n"
		" GameCube Memory Card files (.gci/.gcs/.sav)\n"
		" GameCube Executables with parameters appended (.dol+cli)",
	[SET_FLATTEN_DIR] = "Flatten directory:\n\n"
		"Flattens a directory structure matching a glob pattern."
};

static char *tooltips_network[PAGE_NETWORK_MAX+1] = {
	[SET_INIT_NET] = "Init network at startup:\n\n"
		"Disabled - Do not initialise the BBA even if present (default)\n"
		"Enabled - If a BBA is present, it will be initialised at startup\n\n"
		"If initialised, navigate to the IP in a web browser to backup\n"
		"various data. wiiload is available for iterative development.",
	[SET_FSP_PMTU] = "FSP Path MTU:\n\n"
		"The valid range is between 576 and 2030 bytes (default: 1500).\n"
		"Increasing this value may provide a performance enhancement.\n\n"
		"The maximum packet size on the server should be set to at least\n"
		"this value, minus 40 bytes. The Layer 2 MTU on all involved\n"
		"network interfaces must be set to at least this value.\n\n"
		"Misconfiguration will result in read errors. Users of USB Dolphin\n"
		"need to observe limitations specific to their USB Ethernet adapter."
};

static char *tooltips_game_global[PAGE_GAME_GLOBAL_MAX+1] = {
	[SET_IGR] = "In-Game Reset: (A + Z + Start)\n\n"
		"Reboot - Perform hot reset with a compatible device\n"
		"Apploader - Requires /swiss/patches/apploader.img",
	[SET_BS2BOOT] = "Load GameCube Main Menu:\n\n"
		"When enabled, games will be booted with the GameCube logo\n"
		"screen and Main Menu accessible with patches applied.\n\n"
		"Requires /swiss/patches/ipl.bin on Wii.",
	[SET_FORCE_VIDACTIVE] = "Force Video Active:\n\n"
		"A workaround for GCVideo-DVI firmware version series 3.0,\n"
		"rendered obsolete by 3.1 and later.",
	[SET_PAUSE_AVOUTPUT] = "Pause for resolution change:\n\n"
		"When enabled, a change in active video resolution will pause the\n"
		"game for 2 seconds.",
	[SET_ALL_CHEATS] = "Auto-load cheats:\n\n"
		"If enabled, and a cheats file for a particular game is found\n"
		"e.g. /swiss/cheats/GPOP8D.txt (on a compatible device)\n"
		"then all previously enabled cheats will be re-enabled",
	[SET_WIIRDDBG] = "WiiRD debugging:\n\n"
		"Disabled - Boot as normal (default)\n"
		"Enabled - This will start a game with the WiiRD debugger enabled & paused\n\n"
		"The WiiRD debugger takes up more memory and can cause issues."
};

static char *tooltips_game[PAGE_GAME_DEFAULTS_MAX+1] = {
	[SET_VERT_FILTER] = "Force Vertical Filter:\n\n"
		"For 480i & 576i:\n"
		" Auto - Do nothing (default)\n\n"
		"For 240p & 288p:\n"
		" Auto - Equivalent to 0 (default)\n"
		" 0 - 50%/50% blend with lower lines\n"
		" 1 - 50%/50% blend with upper lines\n"
		" 2 - Discard even lines\n\n"
		"For other video modes:\n"
		" Auto - Equivalent to 0 (default)\n"
		" 0 - 3\327MSAA resolve only\n"
		" 1 - 18.75%/62.5%/18.75% blend\n"
		" 2 - 25%/50%/25% blend (deflicker)",
	[SET_PIXEL_CENTER] = "Fix Pixel Center:\n\n"
		"Not to be confused with the \223480p Pixel Fix\224 on Wii.",
	[SET_ANISO_FILTER] = "Force Anisotropic Filter:\n\n"
		"The GameCube's texture sampling hardware is optimised for the\n"
		"trilinear filtering of 16 bpp textures and the bilinear filtering of\n"
		"32 bpp textures.\n\n"
		"It is not unusual for the performance to randomly plummet once\n"
		"anisotropic filtering is enabled, so do so sparingly.",
	[SET_POLL_RATE] = "Force Polling Rate:\n\n"
		"VSync - Highest compatibility\n"
		"1000Hz - Lowest input latency",
	[SET_INVERT_CAMERA] = "Invert Camera Stick:\n\n"
		"No - Leave C Stick as-is (default)\n"
		"X - Invert X-axis of the C Stick\n"
		"Y - Invert Y-axis of the C Stick\n"
		"X&Y - Invert both axes of the C Stick",
	[SET_SWAP_CAMERA] = "Swap Camera Stick:\n\n"
		"No - Leave C Stick as-is (default)\n"
		"X - Swap X-axis of the C Stick with the Control Stick\n"
		"Y - Swap Y-axis of the C Stick with the Control Stick\n"
		"X&Y - Swap both axes of the C Stick with the Control Stick",
	[SET_TRIGGER_LEVEL] = "Digital Trigger Level:\n\n"
		"Sets the threshold where the L/R Button is fully pressed.",
	[SET_AUDIO_STREAM] = "Emulate Audio Streaming:\n\n"
		"Audio streaming is a hardware feature that allows a compressed\n"
		"audio track to be played in the background by the disc drive.\n\n"
		"Emulation is necessary for devices not attached to the\n"
		"DVD Interface, or for those not implementing it regardless.",
	[SET_READ_SPEED] = "Emulate Read Speed:\n\n"
		"No - Start transfer immediately (default)\n"
		"Yes - Delay transfer to simulate the GameCube disc drive\n"
		"Wii - Delay transfer to simulate the Wii disc drive\n\n"
		"This is necessary to avoid programming mistakes obfuscated by\n"
		"the original medium, or for speedrunning.",
	[SET_EMULATE_ETHERNET] = "Emulate Broadband Adapter:\n\n"
		"Only available with the File Service Protocol or an initialised\n"
		"ETH2GC/GCNET module, where memory constraints permit.\n\n"
		"Packets not destined for the hypervisor are forwarded to the\n"
		"virtual MAC. The virtual MAC address is the same as the\n"
		"physical MAC. The physical MAC/PHY retain their configuration\n"
		"from Swiss, including link speed.",
	[SET_DISABLE_MEMCARD] = "Disable Memory Card:\n\n"
		"Some games misbehave when unexpected devices are present in\n"
		"the memory card slots. When selected, the device will be hidden\n"
		"from the game if present at boot time.",
	[SET_DISABLE_HYPERVISOR] = "Disable Hypervisor:\n\n"
		"Disables all features and bugfixes relying upon the hypervisor,\n"
		"along with prepatching and patch persistence.\n\n"
		"Only available to devices attached to the DVD Interface.",
	[SET_CLEAN_BOOT] = "Prefer Clean Boot:\n\n"
		"When enabled, the GameCube will be reset and the game booted\n"
		"through normal processes with no changes applied.\n"
		"Region restrictions may be applicable.\n\n"
		"Only available to devices attached to the DVD Interface.",
	[SET_RT4K_PROFILE] = "RetroTINK-4K Profile:\n\n"
		"Presses a profile button through a configured ser2net TCP\n"
		"connection to the RetroTINK-4K's serial port."
};

// Number of settings (including Back, Next, Save, Exit buttons) per page
int settings_count_pp[PAGE_MAX+1] = {PAGE_GLOBAL_MAX, PAGE_HARDWARE_MAX, PAGE_INTERFACE_MAX, PAGE_NETWORK_MAX, PAGE_GAME_GLOBAL_MAX, PAGE_GAME_DEFAULTS_MAX, PAGE_GAME_MAX};

char* getDateFormatString(SwissSettings *settings) {
	switch(settings->sramLanguage) {
		case SYS_LANG_JAPANESE:   return "%Y.%m.%d";
		case SYS_LANG_ENGLISH_US: return "%m.%d.%Y";
		default:                  return "%d.%m.%Y";
	}
}

char* getConfigDeviceName(SwissSettings *settings) {
	DEVICEHANDLER_INTERFACE *configDevice = getDeviceByUniqueId(settings->configDeviceId);
	return configDevice != NULL ? (char*)(configDevice->deviceName) : "None";
}

char* getAutoLoadDeviceName(SwissSettings *settings) {
	DEVICEHANDLER_INTERFACE *entryDevice = getDeviceFromPath(settings->autoload);
	return entryDevice != NULL ? (char*)(entryDevice->deviceName) : "None";
}

char* getGameVideoModeString(int gameVMode) {
	return gameVMode <= 0 ? getScanMode() == VI_PROGRESSIVE ? "Progressive (Auto)" : "Interlaced (Auto)" : gameVModeStr[gameVMode];
}

char* get_tooltip(int page_num, int option) {
	char *textPtr = NULL;
	if(page_num == PAGE_GLOBAL) {
		textPtr = tooltips_global[option];
	}
	else if(page_num == PAGE_HARDWARE) {
		textPtr = tooltips_hardware[option];
	}
	else if(page_num == PAGE_INTERFACE) {
		textPtr = tooltips_interface[option];
	}
	else if(page_num == PAGE_NETWORK) {
		textPtr = tooltips_network[option];
	}
	else if(page_num == PAGE_GAME_GLOBAL) {
		textPtr = tooltips_game_global[option];
	}
	else if(page_num == PAGE_GAME_DEFAULTS) {
		textPtr = tooltips_game[option];
	}
	else if(page_num == PAGE_GAME) {
		textPtr = tooltips_game[option];
	}
	return textPtr;
}

void add_tooltip_label(uiDrawObj_t* page, int page_num, int option) {
	if(get_tooltip(page_num, option)) {
		DrawAddChild(page, DrawFadingLabel(484, 61, "Press (Y) for help", 0.65f));
	}
}

void drawSettingEntryDateTime(uiDrawObj_t* page, int *y, char *label, char *key, bool selected, bool enabled) {
	if(selected) {
		DrawAddChild(page, DrawStyledLabel(20, *y, "\225", label_size, ALIGN_LEFT, enabled ? defaultColor:deSelectedColor));
	}
	DrawAddChild(page, DrawStyledLabel(page_x_ofs_key, *y, label, label_size, ALIGN_LEFT, enabled ? defaultColor:deSelectedColor));
	DrawAddChild(page, DrawDateTimeLabel(page_x_ofs_val, *y, key, label_size, ALIGN_LEFT, enabled && selected ? defaultColor:deSelectedColor));
	*y += page_y_line;
}

void drawSettingEntryString(uiDrawObj_t* page, int *y, char *label, char *key, bool selected, bool enabled) {
	if(selected) {
		DrawAddChild(page, DrawStyledLabel(20, *y, "\225", label_size, ALIGN_LEFT, enabled ? defaultColor:deSelectedColor));
	}
	DrawAddChild(page, DrawStyledLabelEllipsis(page_x_ofs_key, *y, label, label_size, ALIGN_LEFT, enabled ? defaultColor:deSelectedColor, page_x_ofs_val-page_x_ofs_key));
	DrawAddChild(page, DrawStyledLabelEllipsis(page_x_ofs_val, *y, key, label_size, ALIGN_LEFT, enabled && selected ? defaultColor:deSelectedColor, (getVideoMode()->fbWidth-45)-page_x_ofs_val));
	*y += page_y_line;
}

void drawSettingEntryBoolean(uiDrawObj_t* page, int *y, char *label, bool boolval, bool selected, bool enabled) {
	drawSettingEntryString(page, y, label, boolval ? "Yes" : "No", selected, enabled);
}

void drawSettingEntryNumeric(uiDrawObj_t* page, int *y, char *label, int num, bool selected, bool enabled) {
	sprintf(txtbuffer, "%i", num);
	drawSettingEntryString(page, y, label, txtbuffer, selected, enabled);
}

uiDrawObj_t* settings_draw_page(int page_num, int option, ConfigEntry *gameConfig) {
	uiDrawObj_t* page = DrawEmptyBox(20,60, getVideoMode()->fbWidth-20, 460);
	char sramHOffsetStr[8];
	char uiVModeStr[20];
	char appsVModeStr[20];
	char exiSpeedStr[22];
	char w5500SpeedStr[22];
	char sramTemperatureStr[8];
	char bbaNetmaskStr[8];
	char forceVOffsetStr[8];
	char triggerLevelStr[8];
	
	// Save Settings to current device (**Shown on all tabs**)
	/** Global Settings (Page 1/) */
	// System Sound [Mono/Stereo]
	// Screen Position [+/-0]
	// System Language [English/German/French/Spanish/Italian/Dutch]
	// SD/IDE Speed [16/32 MHz]
	// Swiss Video Mode [576i (PAL 50Hz), 480i (NTSC 60Hz), 480p (NTSC 60Hz), etc]
	// In-Game Reset [Yes/No]
	// Configuration Device [Writable device name]
	// AVE Compatibility
	// Filebrowser Type [Standard / Carousel]
	// ShowHiddenFiles [Yes/No]
	// Recent List: [On/Lazy/Off]

	/** Advanced Settings (Page 2/) */
	// Enable USB Gecko Debug via Slot B [Yes/No]
	// Hide Unknown file types [Yes/No]	// TODO Implement
	// Stop DVD Motor on startup [Yes/No]
	// Enable WiiRD debugging in Games [Yes/No]
	// Enable File Management [Yes/No]
	// Auto-load cheats [Yes/No]
	// Init network at startup [Yes/No]
	
	/** Current Game Settings - only if a valid GCM file is highlighted (Page 3/) */
	// Force Video Mode [576i (PAL 50Hz), 480i (NTSC 60Hz), 480p (NTSC 60Hz), Auto, etc]
	// Force Horizontal Scale [Auto/1:1/11:10/9:8/640px/656px/672px/704px/720px]
	// Force Vertical Offset [+/-0]
	// Force Vertical Filter [Auto/0/1/2]
	// Force Anisotropic Filter [Yes/No]
	// Force Widescreen [No/3D/2D+3D]
	// Force Text Encoding [Auto/ANSI/SJIS]
	// Disable Audio Streaming [Yes/No]

	bool isNavOption = false;
	// Add paging and save/cancel buttons
	if(page_num != PAGE_MIN) {
		isNavOption = option == settings_count_pp[page_num]-(page_num != PAGE_MAX ? 3:2);
		DrawAddChild(page, DrawSelectableButton(50, page_nav_y, -1, 420, "Back", isNavOption));
	}
	if(page_num != PAGE_MAX) {
		isNavOption = isNavOption || option == settings_count_pp[page_num]-2;
		DrawAddChild(page, DrawSelectableButton(510, page_nav_y, -1, 420, "Next", option == settings_count_pp[page_num]-2 ? B_SELECTED:B_NOSELECT));
	}
	DrawAddChild(page, DrawSelectableButton(120, page_saveexit_y, -1, 455, "Save & Exit", option == settings_count_pp[page_num]-1 ? B_SELECTED:B_NOSELECT));
	DrawAddChild(page, DrawSelectableButton(320, page_saveexit_y, -1, 455, "Discard & Exit", option ==  settings_count_pp[page_num] ? B_SELECTED:B_NOSELECT));
	isNavOption = isNavOption || (option >= settings_count_pp[page_num]-1);
	
	int page_y_ofs = 119;
	// Page specific buttons
	if(page_num == PAGE_GLOBAL) {
		int settings_per_page = 10;
		int scrollBarHeight = 90+(settings_per_page*20);
		int scrollBarTabHeight = (int)((float)scrollBarHeight/(float)SET_PAGE_1_NEXT);
		DrawAddChild(page, DrawVertScrollBar(getVideoMode()->fbWidth-45, 110, 25, scrollBarHeight, (float)((float)option/(float)(SET_PAGE_1_NEXT-1)),scrollBarTabHeight));
		DrawAddChild(page, DrawLabel(page_x_ofs_key, 77, "Global Settings (1/7):"));
		bool tvEnable = swissSettings.aveCompat != AVE_RVL_COMPAT;
		bool rt4kEnable = in_range(swissSettings.aveCompat, GCDIGITAL_COMPAT, GCVIDEO_COMPAT);
		// TODO settings to a new typedef that ties type etc all together, then draw a "page" of these rather than this at some point.
		if(option < SET_RT4K_OPTIM) {
			drawSettingEntryString(page, &page_y_ofs, "System Boot Mode:", swissSettings.sramBoot ? "Production" : "Default", option == SET_SYS_BOOTMODE, true);
			drawSettingEntryString(page, &page_y_ofs, "System Sound:", sramSoundStr[swissSettings.sramSound], option == SET_SYS_SOUND, true);
			drawSettingEntryString(page, &page_y_ofs, "System Video:", sramVideoStr[swissSettings.sramVideo], option == SET_SYS_VIDEO, tvEnable);
			sprintf(sramHOffsetStr, "%+hi", swissSettings.sramHOffset);
			drawSettingEntryString(page, &page_y_ofs, "Screen Position:", sramHOffsetStr, option == SET_SCREEN_POS, true);
			drawSettingEntryString(page, &page_y_ofs, "System Language:", sramLanguageStr[swissSettings.sramLanguage], option == SET_SYS_LANG, true);
			drawSettingEntryDateTime(page, &page_y_ofs, "System Date:", getDateFormatString(&swissSettings), option == SET_SYS_DATE, true);
			drawSettingEntryDateTime(page, &page_y_ofs, "System Time:", "%T", option == SET_SYS_TIME, true);
			drawSettingEntryString(page, &page_y_ofs, "System Time Zone:", swissSettings.timeZone, option == SET_SYS_TIMEZONE, true);
			drawSettingEntryString(page, &page_y_ofs, "Configuration Device:", getConfigDeviceName(&swissSettings), option == SET_CONFIG_DEV, true);
			sprintf(uiVModeStr, "%s %s", getVideoModeString(getVideoModeFromSwissSetting(swissSettings.uiVMode)), swissSettings.uiVMode == 0 ? "(Auto)" : "");
			drawSettingEntryString(page, &page_y_ofs, "Swiss Video Mode:", uiVModeStr, option == SET_SWISS_VIDEOMODE, true);
			sprintf(appsVModeStr, "%s %s", getVideoModeString(getVideoModeFromSwissSetting(swissSettings.appsVMode ? : swissSettings.uiVMode)), swissSettings.appsVMode == 0 ? "(Auto)" : "");
			drawSettingEntryString(page, &page_y_ofs, "Apps Video Mode:", appsVModeStr, option == SET_APPS_VIDEOMODE, true);
		} else {
			drawSettingEntryBoolean(page, &page_y_ofs, "RetroTINK-4K HDMI Input:", swissSettings.rt4kOptim, option == SET_RT4K_OPTIM, rt4kEnable);
			drawSettingEntryBoolean(page, &page_y_ofs, "Disable Controller Recalibration:", swissSettings.disableRecalibration, option == SET_DISABLE_RECALIB, true);
			drawSettingEntryBoolean(page, &page_y_ofs, "Disable Controller Rumble:", swissSettings.disableRumble, option == SET_DISABLE_RUMBLE, true);
			drawSettingEntryString(page, &page_y_ofs, "Enable USB Gecko:", enableUSBGeckoStr[swissSettings.enableUSBGecko], option == SET_ENABLE_USBGECKO, true);
			drawSettingEntryBoolean(page, &page_y_ofs, "Wait for USB Gecko:", swissSettings.waitForUSBGecko, option == SET_WAIT_USBGECKO, true);
		}
	}
	else if(page_num == PAGE_HARDWARE) {
		DrawAddChild(page, DrawLabel(page_x_ofs_key, 77, "Hardware Settings (2/7):"));
		bool dvdEnable = deviceHandler_getDeviceAvailable(&__device_dvd);
		bool dtvEnable = !in_range(swissSettings.aveCompat, AVE_N_DOL_COMPAT, AVE_P_DOL_COMPAT);
		drawSettingEntryBoolean(page, &page_y_ofs, "Init DVD Drive at startup:", swissSettings.initDVDDriveAtStart, option == SET_INIT_DRIVE, dvdEnable);
		drawSettingEntryBoolean(page, &page_y_ofs, "Stop DVD Drive motor:", swissSettings.stopMotor, option == SET_STOP_MOTOR, dvdEnable);
		drawSettingEntryString(page, &page_y_ofs, "Configure Audio Buffer:", configAudioBufferStr[swissSettings.configAudioBuffer], option == SET_AUDIO_BUFFER, dvdEnable);
		sprintf(exiSpeedStr, "%.3g MHz %s", exiSpeeds[swissSettings.exiSpeed], swissSettings.exiSpeed > EXI_SPEED16MHZ ? "(Auto)" : "");
		drawSettingEntryString(page, &page_y_ofs, "SD/IDE-EXI Speed:", exiSpeedStr, option == SET_EXI_SPEED, true);
		sprintf(w5500SpeedStr, "%.3g MHz %s", exiSpeeds[swissSettings.w5500Speed], swissSettings.w5500Speed > EXI_SPEED16MHZ ? "(Auto)" : "");
		drawSettingEntryString(page, &page_y_ofs, "WIZnet W5500 Speed:", w5500SpeedStr, option == SET_W5500_SPEED, true);
		drawSettingEntryString(page, &page_y_ofs, "AVE Compatibility:", aveCompatStr[swissSettings.aveCompat], option == SET_AVE_COMPAT, true);
		drawSettingEntryString(page, &page_y_ofs, "Force DTV Status:", forceDTVStatusStr[swissSettings.forceDTVStatus], option == SET_FORCE_DTVSTATUS, dtvEnable);
		drawSettingEntryString(page, &page_y_ofs, "Simulated MRAM Size:", simulatedMemSizeStr[swissSettings.simulatedMemSize], option == SET_SIMMEMSIZE, true);
		sprintf(sramTemperatureStr, "%+hi\260C", swissSettings.sramTemperature);
		drawSettingEntryString(page, &page_y_ofs, "CPU Temperature Calibration:", sramTemperatureStr, option == SET_TAU_CALIB, is_gamecube());
	}
	else if(page_num == PAGE_INTERFACE) {
		DrawAddChild(page, DrawLabel(page_x_ofs_key, 77, "Interface Settings (3/7):"));
		drawSettingEntryString(page, &page_y_ofs, "File Browser Type:", fileBrowserTypeStr[swissSettings.fileBrowserType], option == SET_FILEBROWSER_TYPE, true);
		drawSettingEntryString(page, &page_y_ofs, "File Browser Type for apps:", fileBrowserTypeStr[swissSettings.appsBrowserType], option == SET_APPSBROWSER_TYPE, true);
		drawSettingEntryString(page, &page_y_ofs, "File Browser Type for games:", fileBrowserTypeStr[swissSettings.gameBrowserType], option == SET_GAMEBROWSER_TYPE, true);
		drawSettingEntryBoolean(page, &page_y_ofs, "File Management:", swissSettings.enableFileManagement, option == SET_FILE_MGMT, true);
		drawSettingEntryString(page, &page_y_ofs, "Recent List:", recentListLevelStr[swissSettings.recentListLevel], option == SET_RECENT_LIST, true);
		drawSettingEntryBoolean(page, &page_y_ofs, "Show hidden files:", swissSettings.showHiddenFiles, option == SET_SHOW_HIDDEN, true);
		drawSettingEntryBoolean(page, &page_y_ofs, "Hide unknown file types:", swissSettings.hideUnknownFileTypes, option == SET_HIDE_UNK, true);
		drawSettingEntryBoolean(page, &page_y_ofs, "Boot without prompts:", swissSettings.autoBoot, option == SET_AUTOBOOT, true);
		drawSettingEntryString(page, &page_y_ofs, "Load at startup:", getAutoLoadDeviceName(&swissSettings), option == SET_AUTOLOAD, true);
		drawSettingEntryString(page, &page_y_ofs, "Flatten directory:", swissSettings.flattenDir, option == SET_FLATTEN_DIR, true);
	}
	else if(page_num == PAGE_NETWORK) {
		int settings_per_page = 10;
		int scrollBarHeight = 90+(settings_per_page*20);
		int scrollBarTabHeight = (int)((float)scrollBarHeight/(float)SET_PAGE_3_BACK);
		DrawAddChild(page, DrawVertScrollBar(getVideoMode()->fbWidth-45, 110, 25, scrollBarHeight, (float)((float)option/(float)(SET_PAGE_3_BACK-1)),scrollBarTabHeight));
		DrawAddChild(page, DrawLabel(page_x_ofs_key, 77, "Network Settings (4/7):"));
		bool netEnable = net_initialized || bba_exists(LOC_ANY);
		// TODO settings to a new typedef that ties type etc all together, then draw a "page" of these rather than this at some point.
		if(option < SET_FTP_USER) {
			drawSettingEntryBoolean(page, &page_y_ofs, "Init network at startup:", swissSettings.initNetworkAtStart, option == SET_INIT_NET, !bba_requires_init());
			drawSettingEntryString(page, &page_y_ofs, "IPv4 Address:", swissSettings.bbaLocalIp, option == SET_BBA_LOCALIP, netEnable);
			sprintf(bbaNetmaskStr, "/%hu", swissSettings.bbaNetmask);
			drawSettingEntryString(page, &page_y_ofs, "IPv4 Netmask:", bbaNetmaskStr, option == SET_BBA_NETMASK, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "IPv4 Gateway:", swissSettings.bbaGateway, option == SET_BBA_GATEWAY, netEnable);
			drawSettingEntryBoolean(page, &page_y_ofs, "IPv4 uses DHCP:", swissSettings.bbaUseDhcp, option == SET_BBA_DHCP, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "FSP Host IP:", swissSettings.fspHostIp, option == SET_FSP_HOSTIP, netEnable);
			drawSettingEntryNumeric(page, &page_y_ofs, "FSP Port:", swissSettings.fspPort, option == SET_FSP_PORT, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "FSP Password:", "*****", option == SET_FSP_PASS, netEnable);
			drawSettingEntryNumeric(page, &page_y_ofs, "FSP Path MTU:", swissSettings.fspPathMtu, option == SET_FSP_PMTU, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "FTP Host IP:", swissSettings.ftpHostIp, option == SET_FTP_HOSTIP, netEnable);
			drawSettingEntryNumeric(page, &page_y_ofs, "FTP Port:", swissSettings.ftpPort, option == SET_FTP_PORT, netEnable);
		} else {
			drawSettingEntryString(page, &page_y_ofs, "FTP Username:", swissSettings.ftpUserName, option == SET_FTP_USER, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "FTP Password:", "*****", option == SET_FTP_PASS, netEnable);
			drawSettingEntryBoolean(page, &page_y_ofs, "FTP PASV Mode:", swissSettings.ftpUsePasv, option == SET_FTP_PASV, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "SMB Host IP:", swissSettings.smbServerIp, option == SET_SMB_HOSTIP, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "SMB Share:", swissSettings.smbShare, option == SET_SMB_SHARE, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "SMB Username:", swissSettings.smbUser, option == SET_SMB_USER, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "SMB Password:", "*****", option == SET_SMB_PASS, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "SNTP Host IP:", swissSettings.sntpHostIp, option == SET_SNTP_HOSTIP, netEnable);
			drawSettingEntryString(page, &page_y_ofs, "RetroTINK-4K Host IP:", swissSettings.rt4kHostIp, option == SET_RT4K_HOSTIP, netEnable);
			drawSettingEntryNumeric(page, &page_y_ofs, "RetroTINK-4K Port:", swissSettings.rt4kPort, option == SET_RT4K_PORT, netEnable);
		}
	}
	else if(page_num == PAGE_GAME_GLOBAL) {
		DrawAddChild(page, DrawLabel(page_x_ofs_key, 77, "Global Game Settings (5/7):"));
		bool enabledVideoPatches = swissSettings.disableVideoPatches < 2;
		bool emulatedMemoryCard = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_MEMCARD);
		bool enabledHypervisor = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->features & FEAT_HYPERVISOR);
		bool dbgEnable = devices[DEVICE_CUR] != &__device_usbgecko && deviceHandler_getDeviceAvailable(&__device_usbgecko);
		drawSettingEntryString(page, &page_y_ofs, "In-Game Reset:", igrTypeStr[swissSettings.igrType], option == SET_IGR, enabledHypervisor);
		drawSettingEntryString(page, &page_y_ofs, "Load GameCube Main Menu:", bs2BootStr[swissSettings.bs2Boot], option == SET_BS2BOOT, true);
		drawSettingEntryBoolean(page, &page_y_ofs, "Emulate Memory Card:", swissSettings.emulateMemoryCard, option == SET_EMULATE_MEMCARD, emulatedMemoryCard);
		drawSettingEntryString(page, &page_y_ofs, "Disable MemCard PRO GameID:", disableMCPGameIDStr[swissSettings.disableMCPGameID], option == SET_DISABLE_MCPGAMEID, true);
		drawSettingEntryString(page, &page_y_ofs, "Disable Video Patches:", disableVideoPatchesStr[swissSettings.disableVideoPatches], option == SET_DISABLE_VIDPATCH, true);
		drawSettingEntryBoolean(page, &page_y_ofs, "Force Video Active:", swissSettings.forceVideoActive, option == SET_FORCE_VIDACTIVE, enabledVideoPatches);
		drawSettingEntryBoolean(page, &page_y_ofs, "Pause for resolution change:", swissSettings.pauseAVOutput, option == SET_PAUSE_AVOUTPUT, enabledHypervisor);
		drawSettingEntryBoolean(page, &page_y_ofs, "Auto-load cheats:", swissSettings.autoCheats, option == SET_ALL_CHEATS, true);
		drawSettingEntryBoolean(page, &page_y_ofs, "WiiRD debugging:", swissSettings.wiirdDebug, option == SET_WIIRDDBG, dbgEnable);
		drawSettingEntryString(page, &page_y_ofs, "Reset to defaults", NULL, option == SET_GLOBAL_DEFAULTS, true);
	}
	else if(page_num == PAGE_GAME_DEFAULTS) {
		int settings_per_page = 10;
		int scrollBarHeight = 90+(settings_per_page*20);
		int scrollBarTabHeight = (int)((float)scrollBarHeight/(float)SET_PAGE_5_BACK);
		DrawAddChild(page, DrawVertScrollBar(getVideoMode()->fbWidth-45, 110, 25, scrollBarHeight, (float)((float)option/(float)(SET_PAGE_5_BACK-1)),scrollBarTabHeight));
		DrawAddChild(page, DrawLabel(page_x_ofs_key, 77, "Default Game Settings (6/7):"));
		bool enabledVideoPatches = swissSettings.disableVideoPatches < 2;
		bool emulatedAudioStream = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_AUDIO_STREAMING);
		bool emulatedReadSpeed = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_READ_SPEED);
		bool emulatedEthernet = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_ETHERNET);
		bool enabledHypervisor = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->features & FEAT_HYPERVISOR);
		bool enabledCleanBoot = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->location & LOC_DVD_CONNECTOR);
		if(option < SET_DEFAULT_INVERT_CAMERA) {
			drawSettingEntryString(page, &page_y_ofs, "Force NTSC Video Mode:", getGameVideoModeString(swissSettings.gameVModeNtsc), option == SET_DEFAULT_NTSC_VIDEOMODE, enabledVideoPatches);
			drawSettingEntryString(page, &page_y_ofs, "Force PAL Video Mode:", getGameVideoModeString(swissSettings.gameVModePal), option == SET_DEFAULT_PAL_VIDEOMODE, enabledVideoPatches);
			drawSettingEntryString(page, &page_y_ofs, "Force Horizontal Scale:", forceHScaleStr[swissSettings.forceHScale], option == SET_DEFAULT_HORIZ_SCALE, enabledVideoPatches);
			sprintf(forceVOffsetStr, "%+hi", swissSettings.forceVOffset);
			drawSettingEntryString(page, &page_y_ofs, "Force Vertical Offset:", forceVOffsetStr, option == SET_DEFAULT_VERT_OFFSET, enabledVideoPatches);
			drawSettingEntryString(page, &page_y_ofs, "Force Vertical Filter:", forceVFilterStr[swissSettings.forceVFilter], option == SET_DEFAULT_VERT_FILTER, enabledVideoPatches);
			drawSettingEntryString(page, &page_y_ofs, "Force Field Rendering:", forceVJitterStr[swissSettings.forceVJitter], option == SET_DEFAULT_FIELD_RENDER, enabledVideoPatches);
			drawSettingEntryString(page, &page_y_ofs, "Fix Pixel Center:", fixPixelCenterStr[swissSettings.fixPixelCenter], option == SET_DEFAULT_PIXEL_CENTER, enabledVideoPatches);
			drawSettingEntryBoolean(page, &page_y_ofs, "Disable Alpha Dithering:", swissSettings.disableDithering, option == SET_DEFAULT_ALPHA_DITHER, enabledVideoPatches);
			drawSettingEntryBoolean(page, &page_y_ofs, "Force Anisotropic Filter:", swissSettings.forceAnisotropy, option == SET_DEFAULT_ANISO_FILTER, true);
			drawSettingEntryString(page, &page_y_ofs, "Force Widescreen:", forceWidescreenStr[swissSettings.forceWidescreen], option == SET_DEFAULT_WIDESCREEN, true);
			drawSettingEntryString(page, &page_y_ofs, "Force Polling Rate:", forcePollRateStr[swissSettings.forcePollRate], option == SET_DEFAULT_POLL_RATE, true);
		} else {
			drawSettingEntryString(page, &page_y_ofs, "Invert Camera Stick:", invertCStickStr[swissSettings.invertCStick], option == SET_DEFAULT_INVERT_CAMERA, true);
			drawSettingEntryString(page, &page_y_ofs, "Swap Camera Stick:", swapCStickStr[swissSettings.swapCStick], option == SET_DEFAULT_SWAP_CAMERA, true);
			sprintf(triggerLevelStr, "%hhu", swissSettings.triggerLevel);
			drawSettingEntryString(page, &page_y_ofs, "Digital Trigger Level:", triggerLevelStr, option == SET_DEFAULT_TRIGGER_LEVEL, true);
			drawSettingEntryString(page, &page_y_ofs, "Emulate Audio Streaming:", emulateAudioStreamStr[swissSettings.emulateAudioStream], option == SET_DEFAULT_AUDIO_STREAM, emulatedAudioStream);
			drawSettingEntryString(page, &page_y_ofs, "Emulate Read Speed:", emulateReadSpeedStr[swissSettings.emulateReadSpeed], option == SET_DEFAULT_READ_SPEED, emulatedReadSpeed);
			drawSettingEntryBoolean(page, &page_y_ofs, "Emulate Broadband Adapter:", swissSettings.emulateEthernet, option == SET_DEFAULT_EMULATE_ETHERNET, emulatedEthernet);
			drawSettingEntryString(page, &page_y_ofs, "Disable Memory Card:", disableMemoryCardStr[swissSettings.disableMemoryCard], option == SET_DEFAULT_DISABLE_MEMCARD, enabledHypervisor);
			drawSettingEntryBoolean(page, &page_y_ofs, "Disable Hypervisor:", swissSettings.disableHypervisor, option == SET_DEFAULT_DISABLE_HYPERVISOR, enabledCleanBoot);
			drawSettingEntryBoolean(page, &page_y_ofs, "Prefer Clean Boot:", swissSettings.preferCleanBoot, option == SET_DEFAULT_CLEAN_BOOT, enabledCleanBoot);
			drawSettingEntryNumeric(page, &page_y_ofs, "RetroTINK-4K Profile:", swissSettings.rt4kProfile, option == SET_DEFAULT_RT4K_PROFILE, is_rt4k_alive());
			drawSettingEntryString(page, &page_y_ofs, "Reset to defaults", NULL, option == SET_DEFAULT_DEFAULTS, true);
		}
	}
	else if(page_num == PAGE_GAME) {
		int settings_per_page = 10;
		int scrollBarHeight = 90+(settings_per_page*20);
		int scrollBarTabHeight = (int)((float)scrollBarHeight/(float)SET_PAGE_6_BACK);
		DrawAddChild(page, DrawVertScrollBar(getVideoMode()->fbWidth-45, 110, 25, scrollBarHeight, (float)((float)option/(float)(SET_PAGE_6_BACK-1)),scrollBarTabHeight));
		DrawAddChild(page, DrawLabel(page_x_ofs_key, 77, "Current Game Settings (7/7):"));
		bool enabledGamePatches = gameConfig != NULL && !gameConfig->forceCleanBoot;
		if(enabledGamePatches) {
			bool enabledVideoPatches = swissSettings.disableVideoPatches < 2;
			bool emulatedAudioStream = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_AUDIO_STREAMING);
			bool emulatedReadSpeed = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_READ_SPEED);
			bool emulatedEthernet = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_ETHERNET);
			bool enabledHypervisor = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->features & FEAT_HYPERVISOR);
			bool enabledCleanBoot = devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->location & LOC_DVD_CONNECTOR);
			if(option < SET_INVERT_CAMERA) {
				drawSettingEntryString(page, &page_y_ofs, "Game Language:", sramLanguageStr[gameConfig->gameLanguage], option == SET_GAME_LANG, true);
				drawSettingEntryString(page, &page_y_ofs, "Force Video Mode:", getGameVideoModeString(gameConfig->gameVMode), option == SET_FORCE_VIDEOMODE, enabledVideoPatches);
				drawSettingEntryString(page, &page_y_ofs, "Force Horizontal Scale:", forceHScaleStr[gameConfig->forceHScale], option == SET_HORIZ_SCALE, enabledVideoPatches);
				sprintf(forceVOffsetStr, "%+hi", gameConfig->forceVOffset);
				drawSettingEntryString(page, &page_y_ofs, "Force Vertical Offset:", forceVOffsetStr, option == SET_VERT_OFFSET, enabledVideoPatches);
				drawSettingEntryString(page, &page_y_ofs, "Force Vertical Filter:", forceVFilterStr[gameConfig->forceVFilter], option == SET_VERT_FILTER, enabledVideoPatches);
				drawSettingEntryString(page, &page_y_ofs, "Force Field Rendering:", forceVJitterStr[gameConfig->forceVJitter], option == SET_FIELD_RENDER, enabledVideoPatches);
				drawSettingEntryString(page, &page_y_ofs, "Fix Pixel Center:", fixPixelCenterStr[gameConfig->fixPixelCenter], option == SET_PIXEL_CENTER, enabledVideoPatches);
				drawSettingEntryBoolean(page, &page_y_ofs, "Disable Alpha Dithering:", gameConfig->disableDithering, option == SET_ALPHA_DITHER, enabledVideoPatches);
				drawSettingEntryBoolean(page, &page_y_ofs, "Force Anisotropic Filter:", gameConfig->forceAnisotropy, option == SET_ANISO_FILTER, true);
				drawSettingEntryString(page, &page_y_ofs, "Force Widescreen:", forceWidescreenStr[gameConfig->forceWidescreen], option == SET_WIDESCREEN, true);
				drawSettingEntryString(page, &page_y_ofs, "Force Polling Rate:", forcePollRateStr[gameConfig->forcePollRate], option == SET_POLL_RATE, true);
			} else {
				drawSettingEntryString(page, &page_y_ofs, "Invert Camera Stick:", invertCStickStr[gameConfig->invertCStick], option == SET_INVERT_CAMERA, true);
				drawSettingEntryString(page, &page_y_ofs, "Swap Camera Stick:", swapCStickStr[gameConfig->swapCStick], option == SET_SWAP_CAMERA, true);
				sprintf(triggerLevelStr, "%hhu", gameConfig->triggerLevel);
				drawSettingEntryString(page, &page_y_ofs, "Digital Trigger Level:", triggerLevelStr, option == SET_TRIGGER_LEVEL, true);
				drawSettingEntryString(page, &page_y_ofs, "Emulate Audio Streaming:", emulateAudioStreamStr[gameConfig->emulateAudioStream], option == SET_AUDIO_STREAM, emulatedAudioStream);
				drawSettingEntryString(page, &page_y_ofs, "Emulate Read Speed:", emulateReadSpeedStr[gameConfig->emulateReadSpeed], option == SET_READ_SPEED, emulatedReadSpeed);
				drawSettingEntryBoolean(page, &page_y_ofs, "Emulate Broadband Adapter:", gameConfig->emulateEthernet, option == SET_EMULATE_ETHERNET, emulatedEthernet);
				drawSettingEntryString(page, &page_y_ofs, "Disable Memory Card:", disableMemoryCardStr[gameConfig->disableMemoryCard], option == SET_DISABLE_MEMCARD, enabledHypervisor);
				drawSettingEntryBoolean(page, &page_y_ofs, "Disable Hypervisor:", gameConfig->disableHypervisor, option == SET_DISABLE_HYPERVISOR, enabledCleanBoot);
				drawSettingEntryBoolean(page, &page_y_ofs, "Prefer Clean Boot:", gameConfig->preferCleanBoot, option == SET_CLEAN_BOOT, enabledCleanBoot);
				drawSettingEntryNumeric(page, &page_y_ofs, "RetroTINK-4K Profile:", gameConfig->rt4kProfile, option == SET_RT4K_PROFILE, is_rt4k_alive());
				drawSettingEntryString(page, &page_y_ofs, "Reset to defaults", NULL, option == SET_DEFAULTS, true);
			}
		}
		else {
			// Just draw the defaults again
			if(option < SET_INVERT_CAMERA) {
				drawSettingEntryString(page, &page_y_ofs, "Game Language:", sramLanguageStr[SRAM_LANGUAGE_MAX], option == SET_GAME_LANG, false);
				drawSettingEntryString(page, &page_y_ofs, "Force Video Mode:", getGameVideoModeString(swissSettings.gameVMode), option == SET_FORCE_VIDEOMODE, false);
				drawSettingEntryString(page, &page_y_ofs, "Force Horizontal Scale:", forceHScaleStr[swissSettings.forceHScale], option == SET_HORIZ_SCALE, false);
				sprintf(forceVOffsetStr, "%+hi", swissSettings.forceVOffset);
				drawSettingEntryString(page, &page_y_ofs, "Force Vertical Offset:", forceVOffsetStr, option == SET_VERT_OFFSET, false);
				drawSettingEntryString(page, &page_y_ofs, "Force Vertical Filter:", forceVFilterStr[swissSettings.forceVFilter], option == SET_VERT_FILTER, false);
				drawSettingEntryString(page, &page_y_ofs, "Force Field Rendering:", forceVJitterStr[swissSettings.forceVJitter], option == SET_FIELD_RENDER, false);
				drawSettingEntryString(page, &page_y_ofs, "Fix Pixel Center:", fixPixelCenterStr[swissSettings.fixPixelCenter], option == SET_PIXEL_CENTER, false);
				drawSettingEntryBoolean(page, &page_y_ofs, "Disable Alpha Dithering:", swissSettings.disableDithering, option == SET_ALPHA_DITHER, false);
				drawSettingEntryBoolean(page, &page_y_ofs, "Force Anisotropic Filter:", swissSettings.forceAnisotropy, option == SET_ANISO_FILTER, false);
				drawSettingEntryString(page, &page_y_ofs, "Force Widescreen:", forceWidescreenStr[swissSettings.forceWidescreen], option == SET_WIDESCREEN, false);
				drawSettingEntryString(page, &page_y_ofs, "Force Polling Rate:", forcePollRateStr[swissSettings.forcePollRate], option == SET_POLL_RATE, false);
			} else {
				drawSettingEntryString(page, &page_y_ofs, "Invert Camera Stick:", invertCStickStr[swissSettings.invertCStick], option == SET_INVERT_CAMERA, false);
				drawSettingEntryString(page, &page_y_ofs, "Swap Camera Stick:", swapCStickStr[swissSettings.swapCStick], option == SET_SWAP_CAMERA, false);
				sprintf(triggerLevelStr, "%hhu", swissSettings.triggerLevel);
				drawSettingEntryString(page, &page_y_ofs, "Digital Trigger Level:", triggerLevelStr, option == SET_TRIGGER_LEVEL, false);
				drawSettingEntryString(page, &page_y_ofs, "Emulate Audio Streaming:", emulateAudioStreamStr[swissSettings.emulateAudioStream], option == SET_AUDIO_STREAM, false);
				drawSettingEntryString(page, &page_y_ofs, "Emulate Read Speed:", emulateReadSpeedStr[swissSettings.emulateReadSpeed], option == SET_READ_SPEED, false);
				drawSettingEntryBoolean(page, &page_y_ofs, "Emulate Broadband Adapter:", swissSettings.emulateEthernet, option == SET_EMULATE_ETHERNET, false);
				drawSettingEntryString(page, &page_y_ofs, "Disable Memory Card:", disableMemoryCardStr[swissSettings.disableMemoryCard], option == SET_DISABLE_MEMCARD, false);
				drawSettingEntryBoolean(page, &page_y_ofs, "Disable Hypervisor:", swissSettings.disableHypervisor, option == SET_DISABLE_HYPERVISOR, false);
				drawSettingEntryBoolean(page, &page_y_ofs, "Prefer Clean Boot:", swissSettings.preferCleanBoot, option == SET_CLEAN_BOOT, false);
				drawSettingEntryNumeric(page, &page_y_ofs, "RetroTINK-4K Profile:", swissSettings.rt4kProfile, option == SET_DEFAULT_RT4K_PROFILE, false);
				drawSettingEntryString(page, &page_y_ofs, "Reset to defaults", NULL, option == SET_DEFAULTS, false);
			}
		}
	}
	// If we have a tooltip for this page/option, add a fading label telling the user to press Y for help
	add_tooltip_label(page, page_num, option);
	
	DrawPublish(page);
	return page;
}

void settings_toggle(int page, int option, int direction, ConfigEntry *gameConfig) {
	if(page == PAGE_GLOBAL) {
		switch(option) {
			case SET_SYS_BOOTMODE:
				swissSettings.sramBoot ^= SYS_BOOT_PRODUCTION;
			break;
			case SET_SYS_SOUND:
				if(in_range(swissSettings.aveCompat, CMPV_DOL_COMPAT, GCVIDEO_COMPAT)) {
					swissSettings.sramSound += direction;
					swissSettings.sramSound = (swissSettings.sramSound + SRAM_SOUND_MAX) % SRAM_SOUND_MAX;
				}
				else {
					swissSettings.sramSound += direction;
					swissSettings.sramSound = (swissSettings.sramSound + 4) % 4;
				}
			break;
			case SET_SYS_VIDEO:
				if(swissSettings.aveCompat != AVE_RVL_COMPAT) {
					swissSettings.sramVideo += direction;
					swissSettings.sramVideo = ((s8)swissSettings.sramVideo + 3) % 3;
				}
			break;
			case SET_SCREEN_POS:
				if(in_range(swissSettings.aveCompat, GCDIGITAL_COMPAT, GCVIDEO_COMPAT)) {
					swissSettings.sramHOffset /= 2;
					swissSettings.sramHOffset += direction;
					swissSettings.sramHOffset *= 2;
				}
				else {
					swissSettings.sramHOffset += direction;
				}
				VIDEO_SetAdjustingValues(swissSettings.sramHOffset, 0);
			break;
			case SET_SYS_LANG:
				swissSettings.sramLanguage += direction;
				swissSettings.sramLanguage = ((s8)swissSettings.sramLanguage + SRAM_LANGUAGE_MAX) % SRAM_LANGUAGE_MAX;
			break;
			case SET_SYS_DATE:
				DrawGetTextEntry(ENTRYMODE_DATE, "System Date", getDateFormatString(&swissSettings), 10);
			break;
			case SET_SYS_TIME:
				DrawGetTextEntry(ENTRYMODE_TIME, "System Time", "%T", 8);
			break;
			case SET_SYS_TIMEZONE:
				if(!select_timezone(swissSettings.timeZone))
					updateTZ(swissSettings.timeZone);
			break;
			case SET_CONFIG_DEV:
			{
				int curDevicePos = -1;
				
				// Set it to the first writable device available
				if(swissSettings.configDeviceId == DEVICE_ID_UNK) {
					for(int i = 0; i < MAX_DEVICES; i++) {
						if(allDevices[i] != NULL && (allDevices[i]->features & FEAT_CONFIG_DEVICE)) {
							swissSettings.configDeviceId = allDevices[i]->deviceUniqueId;
							return;
						}
					}
				}
				
				// get position in allDevices for current save device
				for(int i = 0; i < MAX_DEVICES; i++) {
					if(allDevices[i] != NULL && allDevices[i]->deviceUniqueId == swissSettings.configDeviceId) {
						curDevicePos = i;
						break;
					}
				}

				if(curDevicePos >= 0) {
					if(direction > 0) {
						curDevicePos = allDevices[curDevicePos+1] == NULL ? 0 : curDevicePos+1;
					}
					else {
						curDevicePos = curDevicePos > 0 ? curDevicePos-1 : MAX_DEVICES-1;
					}
					// Go to next writable device
					while((allDevices[curDevicePos] == NULL) || !(allDevices[curDevicePos]->features & FEAT_CONFIG_DEVICE)) {
						curDevicePos += direction;
						curDevicePos = (curDevicePos + MAX_DEVICES) % MAX_DEVICES;
					}
					if(allDevices[curDevicePos] != NULL) {
						swissSettings.configDeviceId = allDevices[curDevicePos]->deviceUniqueId;
					}
				}
			}
			break;
			case SET_SWISS_VIDEOMODE:
				swissSettings.uiVMode += direction;
				swissSettings.uiVMode = (swissSettings.uiVMode + 9) % 9;
			break;
			case SET_APPS_VIDEOMODE:
				swissSettings.appsVMode += direction;
				swissSettings.appsVMode = (swissSettings.appsVMode + 9) % 9;
			break;
			case SET_RT4K_OPTIM:
				if(in_range(swissSettings.aveCompat, GCDIGITAL_COMPAT, GCVIDEO_COMPAT)) {
					swissSettings.rt4kOptim ^= 1;
					switch(swissSettings.aveCompat) {
						case GCDIGITAL_COMPAT:
							sprintf(txtbuffer, "In the \223GCDigital Settings\224 menu,\nset \223Use console DE\224 to %s.", swissSettings.rt4kOptim ? "on (4:3)" : "off");
						break;
						case GCVIDEO_COMPAT:
							sprintf(txtbuffer, "In the GCVideo \223Advanced Settings\224\nmenu, set \223Fix Resolution\224 to %s.", swissSettings.rt4kOptim ? "Off" : "On");
						break;
					}
					uiDrawObj_t *msgBox = DrawPublish(DrawMessageBox(D_INFO, txtbuffer));
					if(!wait_press_AB()) swissSettings.rt4kOptim ^= 1;
					DrawDispose(msgBox);
				}
			break;
			case SET_DISABLE_RECALIB:
				swissSettings.disableRecalibration ^= 1;
			break;
			case SET_DISABLE_RUMBLE:
				swissSettings.disableRumble ^= 1;
			break;
			case SET_ENABLE_USBGECKO:
				swissSettings.enableUSBGecko += direction;
				swissSettings.enableUSBGecko = (swissSettings.enableUSBGecko + USBGECKO_MAX) % USBGECKO_MAX;
			break;
			case SET_WAIT_USBGECKO:
				swissSettings.waitForUSBGecko ^= 1;
			break;
		}
		switch(option) {
			case SET_SYS_VIDEO:
			case SET_SWISS_VIDEOMODE:
			case SET_RT4K_OPTIM:
			{
				// Change Swiss video mode if it was modified.
				GXRModeObj *forcedMode = getVideoModeFromSwissSetting(swissSettings.uiVMode);
				DrawVideoMode(forcedMode);
			}
			break;
		}
	}
	else if(page == PAGE_HARDWARE) {
		switch(option) {
			case SET_INIT_DRIVE:
				if(deviceHandler_getDeviceAvailable(&__device_dvd))
					swissSettings.initDVDDriveAtStart ^= 1;
			break;
			case SET_STOP_MOTOR:
				if(deviceHandler_getDeviceAvailable(&__device_dvd))
					swissSettings.stopMotor ^= 1;
			break;
			case SET_AUDIO_BUFFER:
				if(deviceHandler_getDeviceAvailable(&__device_dvd)) {
					swissSettings.configAudioBuffer += direction;
					swissSettings.configAudioBuffer = (swissSettings.configAudioBuffer + 3) % 3;
				}
			break;
			case SET_EXI_SPEED:
				swissSettings.exiSpeed ^= 1;
			break;
			case SET_W5500_SPEED:
				swissSettings.w5500Speed ^= 1;
			break;
			case SET_AVE_COMPAT:
				swissSettings.aveCompat += direction;
				swissSettings.aveCompat = (swissSettings.aveCompat + AVE_COMPAT_MAX) % AVE_COMPAT_MAX;
			break;
			case SET_FORCE_DTVSTATUS:
				if(!in_range(swissSettings.aveCompat, AVE_N_DOL_COMPAT, AVE_P_DOL_COMPAT)) {
					swissSettings.forceDTVStatus += direction;
					swissSettings.forceDTVStatus = (swissSettings.forceDTVStatus + 3) % 3;
				}
			break;
			case SET_SIMMEMSIZE:
				do {
					swissSettings.simulatedMemSize += direction;
					swissSettings.simulatedMemSize = (swissSettings.simulatedMemSize + 6) % 6;
				} while(simulatedMemSizeInt[swissSettings.simulatedMemSize] > SYS_GetPhysicalMemSize());
			break;
			case SET_TAU_CALIB:
				if(is_gamecube()) {
					swissSettings.sramTemperature += direction * 4;
					if(swissSettings.sramTemperature < -80) swissSettings.sramTemperature = -80;
					if(swissSettings.sramTemperature > +80) swissSettings.sramTemperature = +80;
					__SYS_SetTAUCalibration(swissSettings.sramTemperature);
				}
			break;
		}
		switch(option) {
			case SET_AVE_COMPAT:
			case SET_FORCE_DTVSTATUS:
			{
				// Change Swiss video mode if it was modified.
				GXRModeObj *forcedMode = getVideoModeFromSwissSetting(swissSettings.uiVMode);
				DrawVideoMode(forcedMode);
			}
			break;
		}
	}
	else if(page == PAGE_INTERFACE) {
		switch(option) {
			case SET_FILEBROWSER_TYPE:
				swissSettings.fileBrowserType += direction;
				swissSettings.fileBrowserType = (swissSettings.fileBrowserType + BROWSER_MAX) % BROWSER_MAX;
			break;
			case SET_APPSBROWSER_TYPE:
				swissSettings.appsBrowserType += direction;
				swissSettings.appsBrowserType = (swissSettings.appsBrowserType + BROWSER_MAX) % BROWSER_MAX;
			break;
			case SET_GAMEBROWSER_TYPE:
				swissSettings.gameBrowserType += direction;
				swissSettings.gameBrowserType = (swissSettings.gameBrowserType + BROWSER_MAX) % BROWSER_MAX;
			break;
			case SET_FILE_MGMT:
				swissSettings.enableFileManagement ^= 1;
			break;
			case SET_RECENT_LIST:
				swissSettings.recentListLevel += direction;
				swissSettings.recentListLevel = (swissSettings.recentListLevel + 3) % 3;
			break;
			case SET_SHOW_HIDDEN:
				swissSettings.showHiddenFiles ^= 1;
			break;
			case SET_HIDE_UNK:
				swissSettings.hideUnknownFileTypes ^= 1;
			break;
			case SET_AUTOBOOT:
				swissSettings.autoBoot ^= 1;
			break;
			case SET_AUTOLOAD:
				select_device(DEVICE_DEST);
				if(devices[DEVICE_DEST] != NULL) {
					if(devices[DEVICE_DEST] != devices[DEVICE_CUR]) {
						deviceHandler_setStatEnabled(0);
						if(devices[DEVICE_DEST]->init(devices[DEVICE_DEST]->initial)) {
							deviceHandler_setStatEnabled(1);
							strlcpy(swissSettings.autoload, devices[DEVICE_DEST]->initial->name, sizeof(swissSettings.autoload));
							return;
						}
						deviceHandler_setStatEnabled(1);
					}
					select_dest_dir(devices[DEVICE_DEST]->initial, swissSettings.autoload);
					
					if(devices[DEVICE_DEST] != devices[DEVICE_CUR]) {
						devices[DEVICE_DEST]->deinit(devices[DEVICE_DEST]->initial);
					}
					devices[DEVICE_DEST] = NULL;
				}
			break;
			case SET_FLATTEN_DIR:
				DrawGetTextEntry(ENTRYMODE_NUMERIC|ENTRYMODE_ALPHA, "Flatten directory", &swissSettings.flattenDir, sizeof(swissSettings.flattenDir) - 1);
			break;
		}
	}
	else if(page == PAGE_NETWORK) {
		switch(option) {
			case SET_INIT_NET:
				if(!bba_requires_init())
					swissSettings.initNetworkAtStart ^= 1;
			break;
			case SET_BBA_LOCALIP:
				DrawGetTextEntry(ENTRYMODE_IP, "IPv4 Address", &swissSettings.bbaLocalIp, sizeof(swissSettings.bbaLocalIp) - 1);
			break;
			case SET_BBA_NETMASK:
				DrawGetTextEntry(ENTRYMODE_NUMERIC, "IPv4 Netmask", &swissSettings.bbaNetmask, 2);
			break;
			case SET_BBA_GATEWAY:
				DrawGetTextEntry(ENTRYMODE_IP, "IPv4 Gateway", &swissSettings.bbaGateway, sizeof(swissSettings.bbaGateway) - 1);
			break;
			case SET_BBA_DHCP:
				swissSettings.bbaUseDhcp ^= 1;
			break;
			case SET_FSP_HOSTIP:
				DrawGetTextEntry(ENTRYMODE_IP, "FSP Host IP", &swissSettings.fspHostIp, sizeof(swissSettings.fspHostIp) - 1);
			break;
			case SET_FSP_PORT:
				DrawGetTextEntry(ENTRYMODE_NUMERIC, "FSP Port", &swissSettings.fspPort, 5);
			break;
			case SET_FSP_PASS:
				DrawGetTextEntry(ENTRYMODE_NUMERIC|ENTRYMODE_ALPHA|ENTRYMODE_MASKED, "FSP Password", &swissSettings.fspPassword, sizeof(swissSettings.fspPassword) - 1);
			break;
			case SET_FSP_PMTU:
				DrawGetTextEntry(ENTRYMODE_NUMERIC, "FSP Path MTU", &swissSettings.fspPathMtu, 4);
			break;
			case SET_FTP_HOSTIP:
				DrawGetTextEntry(ENTRYMODE_IP, "FTP Host IP", &swissSettings.ftpHostIp, sizeof(swissSettings.ftpHostIp) - 1);
			break;
			case SET_FTP_PORT:
				DrawGetTextEntry(ENTRYMODE_NUMERIC, "FTP Port", &swissSettings.ftpPort, 5);
			break;
			case SET_FTP_USER:
				DrawGetTextEntry(ENTRYMODE_NUMERIC|ENTRYMODE_ALPHA, "FTP Username", &swissSettings.ftpUserName, sizeof(swissSettings.ftpUserName) - 1);
			break;
			case SET_FTP_PASS:
				DrawGetTextEntry(ENTRYMODE_NUMERIC|ENTRYMODE_ALPHA|ENTRYMODE_MASKED, "FTP Password", &swissSettings.ftpPassword, sizeof(swissSettings.ftpPassword) - 1);
			break;
			case SET_FTP_PASV:
				swissSettings.ftpUsePasv ^= 1;
			break;
			case SET_SMB_HOSTIP:
				DrawGetTextEntry(ENTRYMODE_IP, "SMB Host IP", &swissSettings.smbServerIp, sizeof(swissSettings.smbServerIp) - 1);
			break;
			case SET_SMB_SHARE:
				DrawGetTextEntry(ENTRYMODE_NUMERIC|ENTRYMODE_ALPHA, "SMB Share", &swissSettings.smbShare, sizeof(swissSettings.smbShare) - 1);
			break;
			case SET_SMB_USER:
				DrawGetTextEntry(ENTRYMODE_NUMERIC|ENTRYMODE_ALPHA, "SMB Username", &swissSettings.smbUser, sizeof(swissSettings.smbUser) - 1);
			break;
			case SET_SMB_PASS:
				DrawGetTextEntry(ENTRYMODE_NUMERIC|ENTRYMODE_ALPHA|ENTRYMODE_MASKED, "SMB Password", &swissSettings.smbPassword, sizeof(swissSettings.smbPassword) - 1);
			break;
			case SET_SNTP_HOSTIP:
				DrawGetTextEntry(ENTRYMODE_IP, "SNTP Host IP", &swissSettings.sntpHostIp, sizeof(swissSettings.sntpHostIp) - 1);
			break;
			case SET_RT4K_HOSTIP:
				DrawGetTextEntry(ENTRYMODE_IP, "RetroTINK-4K Host IP", &swissSettings.rt4kHostIp, sizeof(swissSettings.rt4kHostIp) - 1);
			break;
			case SET_RT4K_PORT:
				DrawGetTextEntry(ENTRYMODE_NUMERIC, "RetroTINK-4K Port", &swissSettings.rt4kPort, 5);
			break;
		}
	}
	else if(page == PAGE_GAME_GLOBAL) {
		switch(option) {
			case SET_IGR:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->features & FEAT_HYPERVISOR)) {
					swissSettings.igrType += direction;
					swissSettings.igrType = (swissSettings.igrType + 3) % 3;
				}
			break;
			case SET_BS2BOOT:
				swissSettings.bs2Boot += direction;
				swissSettings.bs2Boot = (swissSettings.bs2Boot + 4) % 4;
			break;
			case SET_EMULATE_MEMCARD:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_MEMCARD))
					swissSettings.emulateMemoryCard ^= 1;
			break;
			case SET_DISABLE_MCPGAMEID:
				swissSettings.disableMCPGameID += direction;
				swissSettings.disableMCPGameID = (swissSettings.disableMCPGameID + 4) % 4;
			break;
			case SET_DISABLE_VIDPATCH:
				swissSettings.disableVideoPatches += direction;
				swissSettings.disableVideoPatches = (swissSettings.disableVideoPatches + 3) % 3;
			break;
			case SET_FORCE_VIDACTIVE:
				if(swissSettings.disableVideoPatches < 2)
					swissSettings.forceVideoActive ^= 1;
			break;
			case SET_PAUSE_AVOUTPUT:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->features & FEAT_HYPERVISOR))
					swissSettings.pauseAVOutput ^= 1;
			break;
			case SET_ALL_CHEATS:
				swissSettings.autoCheats ^= 1;
			break;
			case SET_WIIRDDBG:
				if(devices[DEVICE_CUR] != &__device_usbgecko && deviceHandler_getDeviceAvailable(&__device_usbgecko))
					swissSettings.wiirdDebug ^= 1;
			break;
			case SET_GLOBAL_DEFAULTS:
				if(direction == 0) {
					swissSettings.igrType = 0;
					swissSettings.bs2Boot = 0;
					swissSettings.emulateMemoryCard = 0;
					swissSettings.disableMCPGameID = 0;
					swissSettings.disableVideoPatches = 0;
					swissSettings.forceVideoActive = 0;
					swissSettings.pauseAVOutput = 0;
					swissSettings.autoCheats = 0;
					swissSettings.wiirdDebug = 0;
				}
			break;
		}
	}
	else if(page == PAGE_GAME_DEFAULTS) {
		switch(option) {
			case SET_DEFAULT_NTSC_VIDEOMODE:
				if(swissSettings.disableVideoPatches < 2) {
					swissSettings.gameVModeNtsc += direction;
					swissSettings.gameVModeNtsc = (swissSettings.gameVModeNtsc + 8) % 8;
					if(!getDTVStatus()) {
						while(in_range(swissSettings.gameVModeNtsc, 4, 7)) {
							swissSettings.gameVModeNtsc += direction;
							swissSettings.gameVModeNtsc = (swissSettings.gameVModeNtsc + 8) % 8;
						}
					}
					else if(swissSettings.aveCompat != CMPV_DOL_COMPAT) {
						while(in_range(swissSettings.gameVModeNtsc, 6, 7)) {
							swissSettings.gameVModeNtsc += direction;
							swissSettings.gameVModeNtsc = (swissSettings.gameVModeNtsc + 8) % 8;
						}
					}
				}
			break;
			case SET_DEFAULT_PAL_VIDEOMODE:
				if(swissSettings.disableVideoPatches < 2) {
					swissSettings.gameVModePal += direction;
					swissSettings.gameVModePal = (swissSettings.gameVModePal + 15) % 15;
					if(!getDTVStatus()) {
						while(in_range(swissSettings.gameVModePal, 4, 7) || in_range(swissSettings.gameVModePal, 11, 14)) {
							swissSettings.gameVModePal += direction;
							swissSettings.gameVModePal = (swissSettings.gameVModePal + 15) % 15;
						}
					}
					else if(swissSettings.aveCompat != CMPV_DOL_COMPAT) {
						while(in_range(swissSettings.gameVModePal, 6, 7) || in_range(swissSettings.gameVModePal, 13, 14)) {
							swissSettings.gameVModePal += direction;
							swissSettings.gameVModePal = (swissSettings.gameVModePal + 15) % 15;
						}
					}
				}
			break;
			case SET_DEFAULT_HORIZ_SCALE:
				if(swissSettings.disableVideoPatches < 2) {
					swissSettings.forceHScale += direction;
					swissSettings.forceHScale = (swissSettings.forceHScale + 9) % 9;
				}
			break;
			case SET_DEFAULT_VERT_OFFSET:
				if(swissSettings.disableVideoPatches < 2)
					swissSettings.forceVOffset += direction;
			break;
			case SET_DEFAULT_VERT_FILTER:
				if(swissSettings.disableVideoPatches < 2) {
					swissSettings.forceVFilter += direction;
					swissSettings.forceVFilter = (swissSettings.forceVFilter + 4) % 4;
				}
			break;
			case SET_DEFAULT_FIELD_RENDER:
				if(swissSettings.disableVideoPatches < 2) {
					swissSettings.forceVJitter += direction;
					swissSettings.forceVJitter = (swissSettings.forceVJitter + 4) % 4;
				}
			break;
			case SET_DEFAULT_PIXEL_CENTER:
				if(swissSettings.disableVideoPatches < 2) {
					swissSettings.fixPixelCenter += direction;
					swissSettings.fixPixelCenter = (swissSettings.fixPixelCenter + 3) % 3;
				}
			break;
			case SET_DEFAULT_ALPHA_DITHER:
				if(swissSettings.disableVideoPatches < 2)
					swissSettings.disableDithering ^= 1;
			break;
			case SET_DEFAULT_ANISO_FILTER:
				swissSettings.forceAnisotropy ^= 1;
			break;
			case SET_DEFAULT_WIDESCREEN:
				swissSettings.forceWidescreen += direction;
				swissSettings.forceWidescreen = (swissSettings.forceWidescreen + 3) % 3;
			break;
			case SET_DEFAULT_POLL_RATE:
				swissSettings.forcePollRate += direction;
				swissSettings.forcePollRate = (swissSettings.forcePollRate + 13) % 13;
			break;
			case SET_DEFAULT_INVERT_CAMERA:
				swissSettings.invertCStick += direction;
				swissSettings.invertCStick = (swissSettings.invertCStick + 4) % 4;
			break;
			case SET_DEFAULT_SWAP_CAMERA:
				swissSettings.swapCStick += direction;
				swissSettings.swapCStick = (swissSettings.swapCStick + 4) % 4;
			break;
			case SET_DEFAULT_TRIGGER_LEVEL:
				swissSettings.triggerLevel += direction * 10;
				swissSettings.triggerLevel = (swissSettings.triggerLevel + 210) % 210;
			break;
			case SET_DEFAULT_AUDIO_STREAM:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_AUDIO_STREAMING)) {
					swissSettings.emulateAudioStream += direction;
					swissSettings.emulateAudioStream = (swissSettings.emulateAudioStream + 3) % 3;
				}
			break;
			case SET_DEFAULT_READ_SPEED:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_READ_SPEED)) {
					swissSettings.emulateReadSpeed += direction;
					swissSettings.emulateReadSpeed = (swissSettings.emulateReadSpeed + 3) % 3;
				}
			break;
			case SET_DEFAULT_EMULATE_ETHERNET:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_ETHERNET))
					swissSettings.emulateEthernet ^= 1;
			break;
			case SET_DEFAULT_DISABLE_MEMCARD:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->features & FEAT_HYPERVISOR)) {
					swissSettings.disableMemoryCard += direction;
					swissSettings.disableMemoryCard = (swissSettings.disableMemoryCard + 3) % 3;
				}
			break;
			case SET_DEFAULT_DISABLE_HYPERVISOR:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->location & LOC_DVD_CONNECTOR))
					swissSettings.disableHypervisor ^= 1;
			break;
			case SET_DEFAULT_CLEAN_BOOT:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->location & LOC_DVD_CONNECTOR))
					swissSettings.preferCleanBoot ^= 1;
			break;
			case SET_DEFAULT_RT4K_PROFILE:
				if(is_rt4k_alive()) {
					swissSettings.rt4kProfile += direction;
					swissSettings.rt4kProfile = (swissSettings.rt4kProfile + 13) % 13;
				}
			break;
			case SET_DEFAULT_DEFAULTS:
				if(direction == 0) {
					swissSettings.gameVModeNtsc = 0;
					swissSettings.gameVModePal = 0;
					swissSettings.forceHScale = 0;
					swissSettings.forceVOffset = 0;
					swissSettings.forceVFilter = 0;
					swissSettings.forceVJitter = 0;
					swissSettings.fixPixelCenter = 0;
					swissSettings.disableDithering = 0;
					swissSettings.forceAnisotropy = 0;
					swissSettings.forceWidescreen = 0;
					swissSettings.forcePollRate = 0;
					swissSettings.invertCStick = 0;
					swissSettings.swapCStick = 0;
					swissSettings.triggerLevel = 0;
					swissSettings.emulateAudioStream = 1;
					swissSettings.emulateReadSpeed = 0;
					swissSettings.emulateEthernet = 0;
					swissSettings.disableMemoryCard = 0;
					swissSettings.disableHypervisor = 0;
					swissSettings.preferCleanBoot = 0;
					swissSettings.rt4kProfile = 0;
				}
			break;
		}
		if ((option == SET_DEFAULT_AUDIO_STREAM && swissSettings.emulateAudioStream > 1) ||
			(option == SET_DEFAULT_EMULATE_ETHERNET && swissSettings.emulateEthernet)) {
			uiDrawObj_t *msgBox = DrawPublish(DrawMessageBox(D_WARN, "Turning this on globally may cause certain\ngames to crash from resource exhaustion."));
			if(!wait_press_AB()) settings_toggle(page, option, -direction, gameConfig);
			DrawDispose(msgBox);
		}
	}
	else if(page == PAGE_GAME && gameConfig != NULL && !gameConfig->forceCleanBoot) {
		switch(option) {
			case SET_GAME_LANG:
				gameConfig->gameLanguage += direction;
				gameConfig->gameLanguage = (gameConfig->gameLanguage + 9) % 9;
			break;
			case SET_FORCE_VIDEOMODE:
				if(swissSettings.disableVideoPatches < 2) {
					gameConfig->gameVMode += direction;
					gameConfig->gameVMode = (gameConfig->gameVMode + 15) % 15;
					if(!getDTVStatus()) {
						while(in_range(gameConfig->gameVMode, 4, 7) || in_range(gameConfig->gameVMode, 11, 14)) {
							gameConfig->gameVMode += direction;
							gameConfig->gameVMode = (gameConfig->gameVMode + 15) % 15;
						}
					}
					else if(swissSettings.aveCompat != CMPV_DOL_COMPAT) {
						while(in_range(gameConfig->gameVMode, 6, 7) || in_range(gameConfig->gameVMode, 13, 14)) {
							gameConfig->gameVMode += direction;
							gameConfig->gameVMode = (gameConfig->gameVMode + 15) % 15;
						}
					}
				}
			break;
			case SET_HORIZ_SCALE:
				if(swissSettings.disableVideoPatches < 2) {
					gameConfig->forceHScale += direction;
					gameConfig->forceHScale = (gameConfig->forceHScale + 9) % 9;
				}
			break;
			case SET_VERT_OFFSET:
				if(swissSettings.disableVideoPatches < 2)
					gameConfig->forceVOffset += direction;
			break;
			case SET_VERT_FILTER:
				if(swissSettings.disableVideoPatches < 2) {
					gameConfig->forceVFilter += direction;
					gameConfig->forceVFilter = (gameConfig->forceVFilter + 4) % 4;
				}
			break;
			case SET_FIELD_RENDER:
				if(swissSettings.disableVideoPatches < 2) {
					gameConfig->forceVJitter += direction;
					gameConfig->forceVJitter = (gameConfig->forceVJitter + 4) % 4;
				}
			break;
			case SET_PIXEL_CENTER:
				if(swissSettings.disableVideoPatches < 2) {
					gameConfig->fixPixelCenter += direction;
					gameConfig->fixPixelCenter = (gameConfig->fixPixelCenter + 3) % 3;
				}
			break;
			case SET_ALPHA_DITHER:
				if(swissSettings.disableVideoPatches < 2)
					gameConfig->disableDithering ^= 1;
			break;
			case SET_ANISO_FILTER:
				gameConfig->forceAnisotropy ^= 1;
			break;
			case SET_WIDESCREEN:
				gameConfig->forceWidescreen += direction;
				gameConfig->forceWidescreen = (gameConfig->forceWidescreen + 3) % 3;
			break;
			case SET_POLL_RATE:
				gameConfig->forcePollRate += direction;
				gameConfig->forcePollRate = (gameConfig->forcePollRate + 13) % 13;
			break;
			case SET_INVERT_CAMERA:
				gameConfig->invertCStick += direction;
				gameConfig->invertCStick = (gameConfig->invertCStick + 4) % 4;
			break;
			case SET_SWAP_CAMERA:
				gameConfig->swapCStick += direction;
				gameConfig->swapCStick = (gameConfig->swapCStick + 4) % 4;
			break;
			case SET_TRIGGER_LEVEL:
				gameConfig->triggerLevel += direction * 10;
				gameConfig->triggerLevel = (gameConfig->triggerLevel + 210) % 210;
			break;
			case SET_AUDIO_STREAM:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_AUDIO_STREAMING)) {
					gameConfig->emulateAudioStream += direction;
					gameConfig->emulateAudioStream = (gameConfig->emulateAudioStream + 3) % 3;
				}
			break;
			case SET_READ_SPEED:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_READ_SPEED)) {
					gameConfig->emulateReadSpeed += direction;
					gameConfig->emulateReadSpeed = (gameConfig->emulateReadSpeed + 3) % 3;
				}
			break;
			case SET_EMULATE_ETHERNET:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->emulable & EMU_ETHERNET))
					gameConfig->emulateEthernet ^= 1;
			break;
			case SET_DISABLE_MEMCARD:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->features & FEAT_HYPERVISOR)) {
					gameConfig->disableMemoryCard += direction;
					gameConfig->disableMemoryCard = (gameConfig->disableMemoryCard + 3) % 3;
				}
			break;
			case SET_DISABLE_HYPERVISOR:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->location & LOC_DVD_CONNECTOR))
					gameConfig->disableHypervisor ^= 1;
			break;
			case SET_CLEAN_BOOT:
				if(devices[DEVICE_CUR] == NULL || (devices[DEVICE_CUR]->location & LOC_DVD_CONNECTOR))
					gameConfig->preferCleanBoot ^= 1;
			break;
			case SET_RT4K_PROFILE:
				if(is_rt4k_alive()) {
					gameConfig->rt4kProfile += direction;
					gameConfig->rt4kProfile = (gameConfig->rt4kProfile + 13) % 13;
				}
			break;
			case SET_DEFAULTS:
				if(direction == 0)
					config_defaults(gameConfig);
			break;
		}
	}
}

int show_settings(int page, int option, ConfigEntry *config) {
	wait_network();
	// Copy current settings to a temp copy in case the user cancels out
	if(config != NULL) {
		memcpy(&tempConfig, config, sizeof(ConfigEntry));
	}
	memcpy(&tempSettings, &swissSettings, sizeof(SwissSettings));
	
	GXRModeObj *oldmode = getVideoMode();
	while (padsButtonsHeld() & BUTTON_A){ VIDEO_WaitVSync (); }
	while(1) {
		uiDrawObj_t* settingsPage = settings_draw_page(page, option, config);
		while (!((padsButtonsHeld() & BUTTON_RIGHT)
			|| (padsButtonsHeld() & BUTTON_LEFT)
			|| (padsButtonsHeld() & BUTTON_UP)
			|| (padsButtonsHeld() & BUTTON_DOWN)
			|| (padsButtonsHeld() & BUTTON_B)
			|| (padsButtonsHeld() & BUTTON_A)
			|| (padsButtonsHeld() & BUTTON_Y)
			|| (padsButtonsHeld() & BUTTON_R)
			|| (padsButtonsHeld() & BUTTON_L)))
			{ VIDEO_WaitVSync (); }
		u32 btns = padsButtonsHeld();
		if(btns & BUTTON_Y) {
			char *tooltip = get_tooltip(page, option);
			if(tooltip) {
				uiDrawObj_t* tooltipBox = DrawPublish(DrawTooltip(tooltip));
				while (padsButtonsHeld() & BUTTON_Y){ VIDEO_WaitVSync (); }
				while (!((padsButtonsHeld() & BUTTON_Y) || (padsButtonsHeld() & BUTTON_B))){ VIDEO_WaitVSync (); }
				DrawDispose(tooltipBox);
			}
		}
		if(btns & BUTTON_RIGHT) {
			// If we're on a button (Back, Next, Save, Exit), allow left/right movement
			if((page == PAGE_MIN || page == PAGE_MAX) && (option >= settings_count_pp[page]-2) && option < settings_count_pp[page]) {
				option++;
			}
			else if((page != PAGE_MIN && page != PAGE_MAX) && (option >= settings_count_pp[page]-3) && option < settings_count_pp[page]) {
				option++;
			}
			else {
				settings_toggle(page, option, 1, config);
			}
		}
		if(btns & BUTTON_LEFT) {
			// If we're on a button (Back, Next, Save, Exit), allow left/right movement
			if((page == PAGE_MIN || page == PAGE_MAX) && (option > settings_count_pp[page]-2)) {
				option--;
			}
			else if((page != PAGE_MIN && page != PAGE_MAX) && (option > settings_count_pp[page]-3)) {
				option--;
			}
			else {
				settings_toggle(page, option, -1, config);
			}
		}
		if((btns & BUTTON_DOWN) && option < settings_count_pp[page])
			option++;
		if((btns & BUTTON_UP) && option > PAGE_MIN)
			option--;
		if((btns & BUTTON_R) && page < PAGE_MAX) {
			page++; option = 0;
		}
		if((btns & BUTTON_L) && page > PAGE_MIN) {
			page--; option = 0;
		}
		if((btns & BUTTON_B))
			option = settings_count_pp[page];
		// Handle all options/buttons here
		if((btns & BUTTON_A)) {
			// Generic Save/Cancel/Back/Next button actions
			if(option == settings_count_pp[page]-1) {
				if(tempSettings.sramSound != swissSettings.sramSound && swissSettings.sramSound == DTS_SOUND) {
					uiDrawObj_t *msgBox = DrawPublish(DrawMessageBox(D_WARN, "DTS Digital Surround should only be used\nwith compatible sound systems.\nSpeaker and/or hearing damage may occur."));
					if(!wait_press_AB()) swissSettings.sramSound = tempSettings.sramSound;
					DrawDispose(msgBox);
				}
				uiDrawObj_t *msgBox = DrawPublish(DrawProgressBar(true, 0, "Saving changes\205"));
				// Save settings to SRAM
				swissSettings.sram60Hz = getTVFormat() == VI_EURGB60;
				swissSettings.sramProgressive = getScanMode() == VI_PROGRESSIVE;
				if(in_range(swissSettings.aveCompat, GCDIGITAL_COMPAT, GCVIDEO_COMPAT)) {
					swissSettings.sramHOffset &= ~1;
				}
				VIDEO_SetAdjustingValues(swissSettings.sramHOffset, 0);
				updateTZ(swissSettings.timeZone);
				updateSRAM(&swissSettings, true);
				// Update environment
				config_update_environ();
				// Update our .ini (in memory)
				if(config != NULL) {
					config_defaults(&tempConfig);
					config_update_game(config, &tempConfig, true);
				}
				// flush settings to .ini
				if(config_update_global(true)) {
					rt4k_init();
					msgBox = DrawRepublish(msgBox, DrawMessageBox(D_INFO, "Successfully saved configuration!"));
					sleep(1);
					DrawDispose(msgBox);
				}
				else {
					msgBox = DrawRepublish(msgBox, DrawMessageBox(D_INFO, "Failed to save configuration!"));
					sleep(1);
					DrawDispose(msgBox);
				}
				DrawDispose(settingsPage);
				return 1;
			}
			if(option == settings_count_pp[page]) {
				// Exit without saving (revert)
				if(config != NULL) {
					memcpy(config, &tempConfig, sizeof(ConfigEntry));
				}
				memcpy(&swissSettings, &tempSettings, sizeof(SwissSettings));
				VIDEO_SetAdjustingValues(swissSettings.sramHOffset, 0);
				__SYS_SetTAUCalibration(swissSettings.sramTemperature);
				updateTZ(swissSettings.timeZone);
				DrawDispose(settingsPage);
				DrawVideoMode(oldmode);
				return 0;
			}
			if((page != PAGE_MAX) && (option == settings_count_pp[page]-2)) {
				page++; option = 0;
			}
			if((page != PAGE_MIN) && (option == settings_count_pp[page]-(page != PAGE_MAX ? 3:2))) {
				page--; option = 0;
			}
			// These use text input, allow them to be accessed with the A button
			if(page == PAGE_GLOBAL && in_range(option, SET_SYS_DATE, SET_SYS_TIMEZONE)) {
				settings_toggle(page, option, 0, config);
			}
			if(page == PAGE_INTERFACE && in_range(option, SET_AUTOLOAD, SET_FLATTEN_DIR)) {
				settings_toggle(page, option, 0, config);
			}
			if(page == PAGE_NETWORK && (in_range(option, SET_BBA_LOCALIP, SET_BBA_GATEWAY) ||
										in_range(option, SET_FSP_HOSTIP,  SET_FTP_PASS) ||
										in_range(option, SET_SMB_HOSTIP,  SET_RT4K_PORT))) {
				settings_toggle(page, option, 0, config);
			}
			if(page == PAGE_GAME_GLOBAL && option == SET_GLOBAL_DEFAULTS) {
				settings_toggle(page, option, 0, config);
			}
			if(page == PAGE_GAME_DEFAULTS && option == SET_DEFAULT_DEFAULTS) {
				settings_toggle(page, option, 0, config);
			}
			if(page == PAGE_GAME && option == SET_DEFAULTS) {
				settings_toggle(page, option, 0, config);
			}
		}
		while ((padsButtonsHeld() & BUTTON_RIGHT)
				|| (padsButtonsHeld() & BUTTON_LEFT)
				|| (padsButtonsHeld() & BUTTON_UP)
				|| (padsButtonsHeld() & BUTTON_DOWN)
				|| (padsButtonsHeld() & BUTTON_B)
				|| (padsButtonsHeld() & BUTTON_A)
				|| (padsButtonsHeld() & BUTTON_Y)
				|| (padsButtonsHeld() & BUTTON_R)
				|| (padsButtonsHeld() & BUTTON_L))
			{ VIDEO_WaitVSync (); }
		DrawDispose(settingsPage);
	}
}
