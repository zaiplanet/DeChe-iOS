// Ask iOS to rotate the game to landscape.
//
// Info.plist and SDL_HINT_ORIENTATIONS only declare which orientations are
// allowed. When the app starts while the phone is held upright, or runs inside
// a host app (LiveContainer and similar) whose own Info.plist is used instead,
// iOS can keep the scene in portrait. Requesting the geometry update rotates it.
#import <UIKit/UIKit.h>

#include <SDL2/SDL_syswm.h>
#include "bb_ios.h"

namespace bb {

void request_landscape(SDL_Window *window) {
	SDL_SysWMinfo info;
	SDL_VERSION(&info.version);
	if (!window || !SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_UIKIT) return;
	UIWindow *win = info.info.uikit.window;
	if (!win) return;
	if (@available(iOS 16.0, *)) {
		UIWindowScene *scene = win.windowScene;
		if (!scene) return;
		[win.rootViewController setNeedsUpdateOfSupportedInterfaceOrientations];
		UIWindowSceneGeometryPreferencesIOS *prefs =
			[[UIWindowSceneGeometryPreferencesIOS alloc] initWithInterfaceOrientations:UIInterfaceOrientationMaskLandscape];
		[scene requestGeometryUpdateWithPreferences:prefs errorHandler:^(NSError *error) {
			printf("[ios] landscape request refused: %s\n", error.localizedDescription.UTF8String);
		}];
	} else {
		[[UIDevice currentDevice] setValue:@(UIInterfaceOrientationLandscapeRight) forKey:@"orientation"];
		[UIViewController attemptRotationToDeviceOrientation];
	}
}

}
