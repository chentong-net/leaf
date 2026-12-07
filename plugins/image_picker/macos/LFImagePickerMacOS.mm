#import <AppKit/AppKit.h>
#import <PhotosUI/PhotosUI.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "LFImagePicker.h"
#include "plugin/LFPlugin.h"

#include <algorithm>
#include <utility>

namespace {

std::string toUtf8(NSString* value) {
    if (value.length == 0) return {};
    const char* text = value.UTF8String;
    return text ? std::string(text) : std::string();
}

NSString* mimeTypeForIdentifier(NSString* identifier) {
    UTType* type = identifier.length > 0 ? [UTType typeWithIdentifier:identifier] : nil;
    return type.preferredMIMEType ?: @"";
}

NSString* preferredImageTypeIdentifier(NSItemProvider* provider) {
    for (NSString* identifier in provider.registeredTypeIdentifiers) {
        UTType* type = [UTType typeWithIdentifier:identifier];
        if (type != nil && [type conformsToType:UTTypeImage]) {
            return identifier;
        }
    }
    return nil;
}

NSDictionary* parseJSONObject(NSString* json) {
    if (json.length == 0) return @{};
    NSData* data = [json dataUsingEncoding:NSUTF8StringEncoding];
    if (!data) return nil;
    id value = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    return [value isKindOfClass:[NSDictionary class]] ? value : nil;
}

NSString* jsonString(NSDictionary* object) {
    NSData* data = [NSJSONSerialization dataWithJSONObject:object options:0 error:nil];
    return data ? [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] : nil;
}

} // namespace

@interface LFImagePickerMacDelegate : NSObject <PHPickerViewControllerDelegate>
@property(nonatomic, strong, nullable) PHPickerViewController* picker;
@property(nonatomic, strong, nullable) NSWindow* hostWindow;
@property(nonatomic, copy, nullable) void (^completion)(LFImagePickResult);
@end

@implementation LFImagePickerMacDelegate {
    NSInteger _maxSelection;
}

- (BOOL)isPicking {
    return self.completion != nil;
}

- (void)startWithMaxSelection:(NSInteger)maxSelection
                   completion:(void (^)(LFImagePickResult))completion {
    _maxSelection = std::max<NSInteger>(1, maxSelection);
    self.completion = completion;

    PHPickerConfiguration* configuration = [[PHPickerConfiguration alloc] init];
    configuration.filter = [PHPickerFilter imagesFilter];
    configuration.selectionLimit = _maxSelection;
    configuration.preferredAssetRepresentationMode =
            PHPickerConfigurationAssetRepresentationModeCurrent;
    if (@available(macOS 14.0, *)) {
        configuration.selection = PHPickerConfigurationSelectionOrdered;
    }

    self.picker = [[PHPickerViewController alloc] initWithConfiguration:configuration];
    self.picker.delegate = self;

    NSWindow* parent = NSApp.keyWindow ?: NSApp.mainWindow;
    if (parent == nil) {
        [self finishWithError:@"context_unavailable" message:@"没有可用的 macOS 窗口"];
        return;
    }

    self.hostWindow = [NSWindow windowWithContentViewController:self.picker];
    self.hostWindow.title = @"选择图片";
    [self.hostWindow setContentSize:NSMakeSize(760.0, 560.0)];
    [parent beginSheet:self.hostWindow completionHandler:nil];
}

- (void)picker:(PHPickerViewController*)picker
        didFinishPicking:(NSArray<PHPickerResult*>*)results {
    [self closePicker];
    if (results.count == 0) {
        LFImagePickResult result;
        result.canceled = true;
        result.errorCode = "canceled";
        result.error = "canceled";
        [self finishWithResult:std::move(result)];
        return;
    }

    NSString* selectionID =
            [@"ip_" stringByAppendingString:NSUUID.UUID.UUIDString.lowercaseString];
    NSFileManager* manager = NSFileManager.defaultManager;
    NSString* root = [NSTemporaryDirectory() stringByAppendingPathComponent:@"leaf/image_picker"];
    NSString* directory = [root stringByAppendingPathComponent:selectionID];
    if (![manager createDirectoryAtPath:directory
            withIntermediateDirectories:YES
                             attributes:nil
                                  error:nil]) {
        [self finishWithError:@"temporary_file_failed" message:@"无法创建图片临时目录"];
        return;
    }

    __block NSMutableArray<NSDictionary*>* images =
            [NSMutableArray arrayWithCapacity:results.count];
    dispatch_group_t group = dispatch_group_create();
    dispatch_queue_t queue = dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0);

    [results enumerateObjectsUsingBlock:^(PHPickerResult* result, NSUInteger index, BOOL* stop) {
        (void)stop;
        dispatch_group_enter(group);
        [self importResult:result
                       index:index
                  directory:directory
                      queue:queue
                 completion:^(NSDictionary* image) {
            @synchronized(images) {
                if (image != nil) [images addObject:image];
            }
            dispatch_group_leave(group);
        }];
    }];

    __weak typeof(self) weakSelf = self;
    dispatch_group_notify(group, dispatch_get_main_queue(), ^{
        LFImagePickerMacDelegate* strongSelf = weakSelf;
        if (strongSelf == nil) return;
        if (images.count == 0) {
            [manager removeItemAtPath:directory error:nil];
            [strongSelf finishWithError:@"import_failed" message:@"无法导入所选图片"];
            return;
        }

        LFImagePickResult pickResult;
        pickResult.ok = true;
        pickResult.selectionID = toUtf8(selectionID);
        for (NSDictionary* image in images) {
            LFImageInfo info;
            info.path = toUtf8(image[@"path"]);
            info.name = toUtf8(image[@"name"]);
            info.mimeType = toUtf8(image[@"mimeType"]);
            info.size = [image[@"size"] longLongValue];
            info.width = [image[@"width"] intValue];
            info.height = [image[@"height"] intValue];
            if (!info.path.empty()) pickResult.images.push_back(std::move(info));
        }
        [strongSelf finishWithResult:std::move(pickResult)];
    });
}

- (void)importResult:(PHPickerResult*)result
               index:(NSUInteger)index
           directory:(NSString*)directory
               queue:(dispatch_queue_t)queue
          completion:(void (^)(NSDictionary*))completion {
    NSString* identifier = preferredImageTypeIdentifier(result.itemProvider);
    if (identifier.length == 0) {
        completion(nil);
        return;
    }

    UTType* type = [UTType typeWithIdentifier:identifier];
    NSString* extension = type.preferredFilenameExtension ?: @"img";
    NSString* suggested = result.itemProvider.suggestedName;
    if (suggested.length == 0) {
        suggested = [NSString stringWithFormat:@"image_%lu", (unsigned long)index];
    }
    NSString* safeName = [self sanitizeName:suggested];
    if (![safeName.pathExtension.lowercaseString isEqualToString:extension.lowercaseString]) {
        safeName = [[safeName stringByDeletingPathExtension]
                stringByAppendingPathExtension:extension];
    }
    NSString* destination =
            [directory stringByAppendingPathComponent:
                    [NSString stringWithFormat:@"%lu_%@", (unsigned long)index, safeName]];

    void (^finishFile)(NSURL*, NSError*) = ^(NSURL* source, NSError* error) {
        if (error != nil || source == nil) {
            completion(nil);
            return;
        }
        dispatch_async(queue, ^{
            NSError* copyError = nil;
            [[NSFileManager defaultManager] copyItemAtURL:source
                                                    toURL:[NSURL fileURLWithPath:destination]
                                                    error:&copyError];
            if (copyError != nil) {
                completion(nil);
                return;
            }
            completion([self imagePayloadAtPath:destination
                                           mimeType:mimeTypeForIdentifier(identifier)]);
        });
    };

    [result.itemProvider loadFileRepresentationForTypeIdentifier:identifier
                                               completionHandler:finishFile];
}

- (NSDictionary*)imagePayloadAtPath:(NSString*)path mimeType:(NSString*)mimeType {
    NSDictionary* attributes =
            [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil];
    NSNumber* size = attributes[NSFileSize] ?: @0;
    NSImage* image = [[NSImage alloc] initWithContentsOfFile:path];
    NSSize pixelSize = NSZeroSize;
    if (image != nil) {
        NSBitmapImageRep* representation =
                (NSBitmapImageRep*)image.representations.firstObject;
        if (representation != nil) {
            pixelSize = NSMakeSize(representation.pixelsWide, representation.pixelsHigh);
        } else {
            pixelSize = image.size;
        }
    }
    return @{
        @"path": path ?: @"",
        @"name": path.lastPathComponent ?: @"",
        @"mimeType": mimeType ?: @"",
        @"size": size,
        @"width": @(std::max(0, (int)llround(pixelSize.width))),
        @"height": @(std::max(0, (int)llround(pixelSize.height))),
    };
}

- (NSString*)sanitizeName:(NSString*)name {
    NSCharacterSet* invalid =
            [NSCharacterSet characterSetWithCharactersInString:@"\\/:*?\"<>|"];
    NSMutableString* output = [NSMutableString stringWithCapacity:name.length];
    for (NSUInteger index = 0; index < name.length; ++index) {
        unichar character = [name characterAtIndex:index];
        [output appendString:[invalid characterIsMember:character] ? @"_" : [NSString stringWithFormat:@"%C", character]];
    }
    return output.length > 0 ? output : @"image";
}

- (void)closePicker {
    NSWindow* parent = self.hostWindow.sheetParent;
    if (parent != nil && self.hostWindow != nil) {
        [parent endSheet:self.hostWindow];
    }
    [self.hostWindow orderOut:nil];
    self.hostWindow = nil;
    self.picker = nil;
}

- (void)finishWithError:(NSString*)code message:(NSString*)message {
    LFImagePickResult result;
    result.errorCode = toUtf8(code);
    result.error = toUtf8(message);
    [self finishWithResult:std::move(result)];
}

- (void)finishWithResult:(LFImagePickResult)result {
    void (^completion)(LFImagePickResult) = self.completion;
    self.completion = nil;
    if (completion != nil) completion(std::move(result));
}

@end

namespace {

LFImagePickerMacDelegate* pickerDelegate() {
    static LFImagePickerMacDelegate* delegate = [[LFImagePickerMacDelegate alloc] init];
    return delegate;
}

} // namespace

void LFImagePicker::pickImages(
        const LFImagePickerOptions& options,
        LFImagePickCallback callback) {
    if (!callback) return;
    LFPluginCenter::dispatchToMain([options, callback = std::move(callback)]() mutable {
        LFImagePickerMacDelegate* delegate = pickerDelegate();
        if ([delegate isPicking]) {
            LFImagePickResult result;
            result.errorCode = "pick_in_progress";
            result.error = "已有图片选择器正在运行";
            callback(result);
            return;
        }
        [delegate startWithMaxSelection:options.maxSelection
                            completion:[callback = std::move(callback)]
                                             (LFImagePickResult result) mutable {
            LFPluginCenter::dispatchToMain(
                    [callback = std::move(callback), result = std::move(result)]() mutable {
                        callback(result);
                    }
            );
        }];
    });
}

void LFImagePicker::release(const std::string& selectionID) {
    if (selectionID.empty()) return;
    LFPluginCenter::dispatchToMain([selectionID]() {
        NSString* identifier = [NSString stringWithUTF8String:selectionID.c_str()];
        NSString* directory = [[NSTemporaryDirectory()
                stringByAppendingPathComponent:@"leaf/image_picker"]
                stringByAppendingPathComponent:identifier];
        [NSFileManager.defaultManager removeItemAtPath:directory error:nil];
    });
}
