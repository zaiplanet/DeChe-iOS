#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <SDL2/SDL_syswm.h>
#include "bb_save_files.hpp"
#include <memory>
#include <utility>

@interface DeCheSavePicker : NSObject <UIDocumentPickerDelegate, UIAdaptivePresentationControllerDelegate> {
@public
	bb::PickCompletion finish;
}
@end

// UIDocumentPickerViewController holds a weak delegate.
static DeCheSavePicker *activePicker;

@implementation DeCheSavePicker
- (void)cancel {
	if (activePicker != self) return;
	auto done = std::move(finish);
	activePicker = nil;
	done(bb::ImportedSave{});
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller {
	[self cancel];
}
- (void)presentationControllerDidDismiss:(UIPresentationController *)controller {
	[self cancel];
}
- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
	if (activePicker != self) return;
	NSURL *url = urls.firstObject;
	if (!url) { [self cancel]; return; }
	auto done = std::move(finish);
	activePicker = nil;
	// Some local files need no security scope. Balance access when granted
	// and coordinate exactly one read, including iCloud downloads, off the UI.
	BOOL scoped = [url startAccessingSecurityScopedResource];
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
		@autoreleasepool {
			auto save = std::make_shared<bb::ImportedSave>(bb::SaveResult::read_error);
			NSFileCoordinator *reader = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
			NSError *error = nil;
			[reader coordinateReadingItemAtURL:url options:0 error:&error byAccessor:^(NSURL *file) {
				if (file.isFileURL && file.fileSystemRepresentation)
					*save = bb::ImportedSave::read(file.fileSystemRepresentation);
			}];
			if (scoped) [url stopAccessingSecurityScopedResource];
			if (error) *save = bb::ImportedSave(bb::SaveResult::read_error);
			dispatch_async(dispatch_get_main_queue(), ^{ done(std::move(*save)); });
		}
	});
}
@end

void bb::choose_offline_save(PickCompletion finished) {
	SDL_SysWMinfo info{};
	SDL_VERSION(&info.version);
	SDL_Window *window = SDL_GL_GetCurrentWindow();
	if (!window || !SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_UIKIT) {
		finished(ImportedSave(SaveResult::read_error));
		return;
	}
	UIViewController *root = info.info.uikit.window.rootViewController;
	UTType *saveType = [UTType typeWithIdentifier:@"com.zaiplanet.deche.save"];
	if (!root || root.presentedViewController || activePicker || !saveType) {
		finished(ImportedSave(SaveResult::read_error));
		return;
	}
	UIDocumentPickerViewController *picker = [[UIDocumentPickerViewController alloc]
		initForOpeningContentTypes:@[saveType] asCopy:NO];
	picker.allowsMultipleSelection = NO;
	activePicker = [[DeCheSavePicker alloc] init];
	activePicker->finish = std::move(finished);
	picker.delegate = activePicker;
	picker.presentationController.delegate = activePicker;
	[root presentViewController:picker animated:YES completion:nil];
}
