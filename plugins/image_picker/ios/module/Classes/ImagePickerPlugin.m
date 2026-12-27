#import "ImagePickerPlugin.h"

#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

static const int32_t REQUEST_ERROR_INVALID_ARGS = -1;
static const int32_t REQUEST_ERROR_IMPORT_FAILED = -2;
static const int32_t REQUEST_ERROR_CONTEXT_UNAVAILABLE = -10;
static const int32_t REQUEST_ERROR_PICK_IN_PROGRESS = -11;
static const int32_t REQUEST_ERROR_OPEN_PICKER_FAILED = -12;

@interface ImagePickerPending : NSObject
@property(nonatomic, assign) int32_t requestId;
@property(nonatomic, strong) id<LeafResult> result;
@end

@implementation ImagePickerPending
@end

@interface ImagePickerPlugin () <UIAdaptivePresentationControllerDelegate>
@property(nonatomic, weak) UIViewController *presentingViewController;
@property(nonatomic, strong, nullable) ImagePickerPending *pending;
@property(nonatomic, strong, nullable) PHPickerViewController *picker;
@end

@implementation ImagePickerPlugin

- (instancetype)initWithPresentingViewController:(UIViewController *)presentingViewController {
    self = [super init];
    if (self) {
        _presentingViewController = presentingViewController;
    }
    return self;
}

- (NSString *)pluginName {
    return @"ImagePickerPlugin";
}

- (BOOL)canHandle:(NSString *)method {
    return [method isEqualToString:@"image_picker.pick"]
        || [method isEqualToString:@"image_picker.release"];
}

- (void)onMethodCall:(id<LeafMethodCall>)call result:(id<LeafResult>)result {
    if (![NSThread isMainThread]) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [self onMethodCall:call result:result];
        });
        return;
    }

    if ([call.method isEqualToString:@"image_picker.pick"]) {
        [self handlePick:call result:result];
        return;
    }
    if ([call.method isEqualToString:@"image_picker.release"]) {
        [self handleRelease:call result:result];
        return;
    }
    [result error:call.requestId code:-404 error:@"method_not_implemented" canceled:NO];
}

- (void)handlePick:(id<LeafMethodCall>)call result:(id<LeafResult>)result {
    if (self.pending != nil) {
        [result error:call.requestId
                 code:REQUEST_ERROR_PICK_IN_PROGRESS
                error:@"pick_in_progress"
             canceled:NO];
        return;
    }

    NSDictionary *args = [self parseArgs:call.args];
    if (args == nil) {
        [result error:call.requestId code:REQUEST_ERROR_INVALID_ARGS error:@"invalid_args" canceled:NO];
        return;
    }
    NSInteger maxSelection = [args[@"maxSelection"] integerValue];
    maxSelection = MAX(1, maxSelection);

    UIViewController *presenter = [self resolvePresenter];
    if (presenter == nil) {
        [result error:call.requestId
                 code:REQUEST_ERROR_CONTEXT_UNAVAILABLE
                error:@"context_unavailable"
             canceled:NO];
        return;
    }

    ImagePickerPending *pending = [[ImagePickerPending alloc] init];
    pending.requestId = call.requestId;
    pending.result = result;
    self.pending = pending;

    PHPickerConfiguration *configuration = [[PHPickerConfiguration alloc] init];
    configuration.filter = [PHPickerFilter imagesFilter];
    configuration.selectionLimit = maxSelection;
    configuration.preferredAssetRepresentationMode =
            PHPickerConfigurationAssetRepresentationModeCurrent;
    configuration.selection = PHPickerConfigurationSelectionOrdered;

    PHPickerViewController *picker =
            [[PHPickerViewController alloc] initWithConfiguration:configuration];
    picker.delegate = self;
    picker.presentationController.delegate = self;
    self.picker = picker;

    @try {
        [presenter presentViewController:picker animated:YES completion:nil];
    } @catch (__unused NSException *exception) {
        self.pending = nil;
        self.picker = nil;
        [result error:call.requestId code:REQUEST_ERROR_OPEN_PICKER_FAILED error:@"open_picker_failed" canceled:NO];
    }
}

- (void)picker:(PHPickerViewController *)picker
        didFinishPicking:(NSArray<PHPickerResult *> *)results {
    [picker dismissViewControllerAnimated:YES completion:nil];
    self.picker = nil;

    ImagePickerPending *pending = self.pending;
    self.pending = nil;
    if (pending == nil) return;
    if (results.count == 0) {
        [pending.result error:pending.requestId code:0 error:@"canceled" canceled:YES];
        return;
    }

    NSString *selectionID =
            [@"ip_" stringByAppendingString:NSUUID.UUID.UUIDString.lowercaseString];
    NSFileManager *manager = [NSFileManager defaultManager];
    NSString *root = [[self cacheRoot] stringByAppendingPathComponent:@"leaf/image_picker"];
    NSString *directory = [root stringByAppendingPathComponent:selectionID];
    NSError *directoryError = nil;
    if (![manager createDirectoryAtPath:directory
            withIntermediateDirectories:YES
                             attributes:nil
                                  error:&directoryError]) {
        [pending.result error:pending.requestId
                         code:REQUEST_ERROR_IMPORT_FAILED
                        error:@"temporary_file_failed"
                     canceled:NO];
        return;
    }

    NSMutableArray *ordered = [NSMutableArray arrayWithCapacity:results.count];
    for (NSUInteger index = 0; index < results.count; ++index) {
        [ordered addObject:NSNull.null];
    }
    dispatch_group_t group = dispatch_group_create();
    dispatch_queue_t queue =
            dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0);

    [results enumerateObjectsUsingBlock:^(PHPickerResult *item, NSUInteger index, BOOL *stop) {
        (void)stop;
        dispatch_group_enter(group);
        [self importResult:item
                     index:index
                 directory:directory
                     queue:queue
                completion:^(NSDictionary *image) {
            if (image != nil) {
                @synchronized(ordered) {
                    ordered[index] = image;
                }
            }
            dispatch_group_leave(group);
        }];
    }];

    __weak typeof(self) weakSelf = self;
    dispatch_group_notify(group, dispatch_get_main_queue(), ^{
        ImagePickerPlugin *strongSelf = weakSelf;
        if (strongSelf == nil) return;

        NSMutableArray *images = [NSMutableArray array];
        for (id image in ordered) {
            if ([image isKindOfClass:[NSDictionary class]]) {
                [images addObject:image];
            }
        }
        if (images.count == 0) {
            [manager removeItemAtPath:directory error:nil];
            [pending.result error:pending.requestId
                             code:REQUEST_ERROR_IMPORT_FAILED
                            error:@"import_failed"
                         canceled:NO];
            return;
        }

        NSDictionary *payload = @{
            @"selectionID": selectionID,
            @"images": images,
        };
        NSString *json = [strongSelf jsonString:payload];
        if (json.length == 0) {
            [manager removeItemAtPath:directory error:nil];
            [pending.result error:pending.requestId
                             code:REQUEST_ERROR_IMPORT_FAILED
                            error:@"serialize_result_failed"
                         canceled:NO];
            return;
        }
        [pending.result success:pending.requestId data:json];
    });
}

- (void)presentationControllerDidDismiss:
        (UIPresentationController *)presentationController {
    (void)presentationController;
    self.picker = nil;
    ImagePickerPending *pending = self.pending;
    self.pending = nil;
    if (pending == nil) return;
    [pending.result error:pending.requestId
                     code:0
                    error:@"canceled"
                 canceled:YES];
}

- (void)importResult:(PHPickerResult *)result
               index:(NSUInteger)index
           directory:(NSString *)directory
               queue:(dispatch_queue_t)queue
          completion:(void (^)(NSDictionary * _Nullable))completion {
    NSString *identifier = [self preferredImageTypeIdentifier:result.itemProvider];
    if (identifier.length == 0) {
        completion(nil);
        return;
    }

    UTType *type = [UTType typeWithIdentifier:identifier];
    NSString *extension = type.preferredFilenameExtension ?: @"img";
    NSString *name = result.itemProvider.suggestedName ?: [NSString stringWithFormat:@"image_%lu", (unsigned long)index];
    name = [self sanitizeName:name];
    if (![name.pathExtension.lowercaseString isEqualToString:extension.lowercaseString]) {
        name = [[name stringByDeletingPathExtension] stringByAppendingPathExtension:extension];
    }
    NSString *filename = [NSString stringWithFormat:@"%lu_%@", (unsigned long)index, name];
    NSString *destination = [directory stringByAppendingPathComponent:filename];

    void (^finish)(NSURL * _Nullable, NSError * _Nullable) =
            ^(NSURL *source, NSError *error) {
        if (source == nil || error != nil) {
            completion(nil);
            return;
        }

        NSError *copyError = nil;
        [[NSFileManager defaultManager] copyItemAtURL:source
                                                toURL:[NSURL fileURLWithPath:destination]
                                                error:&copyError];
        if (copyError != nil) {
            completion(nil);
            return;
        }

        dispatch_async(queue, ^{
            completion([self payloadForPath:destination
                                   mimeType:type.preferredMIMEType ?: @""]);
        });
    };

    [result.itemProvider loadFileRepresentationForTypeIdentifier:identifier
                                               completionHandler:finish];
}

- (NSDictionary *)payloadForPath:(NSString *)path mimeType:(NSString *)mimeType {
    NSDictionary *attributes =
            [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil];
    NSNumber *size = attributes[NSFileSize] ?: @0;
    int width = 0;
    int height = 0;

    NSURL *url = [NSURL fileURLWithPath:path];
    CGImageSourceRef source = CGImageSourceCreateWithURL((__bridge CFURLRef)url, nil);
    if (source != nil) {
        NSDictionary *properties = CFBridgingRelease(
                CGImageSourceCopyPropertiesAtIndex(source, 0, nil));
        width = [properties[(NSString *)kCGImagePropertyPixelWidth] intValue];
        height = [properties[(NSString *)kCGImagePropertyPixelHeight] intValue];
        CFRelease(source);
    }
    return @{
        @"path": path ?: @"",
        @"name": path.lastPathComponent ?: @"",
        @"mimeType": mimeType ?: @"",
        @"size": size,
        @"width": @(MAX(0, width)),
        @"height": @(MAX(0, height)),
    };
}

- (void)handleRelease:(id<LeafMethodCall>)call result:(id<LeafResult>)result {
    NSDictionary *args = [self parseArgs:call.args];
    NSString *selectionID = [args[@"selectionID"] isKindOfClass:[NSString class]]
            ? args[@"selectionID"]
            : @"";
    if (selectionID.length == 0) {
        [result error:call.requestId code:REQUEST_ERROR_INVALID_ARGS error:@"invalid_args" canceled:NO];
        return;
    }
    NSString *directory = [[[self cacheRoot]
            stringByAppendingPathComponent:@"leaf/image_picker"]
            stringByAppendingPathComponent:selectionID];
    [[NSFileManager defaultManager] removeItemAtPath:directory error:nil];
    [result success:call.requestId data:@"{}"];
}

- (NSString *)preferredImageTypeIdentifier:(NSItemProvider *)provider {
    for (NSString *identifier in provider.registeredTypeIdentifiers) {
        UTType *type = [UTType typeWithIdentifier:identifier];
        if (type != nil && [type conformsToType:UTTypeImage]) {
            return identifier;
        }
    }
    return @"";
}

- (NSString *)cacheRoot {
    NSArray<NSString *> *paths =
            NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES);
    return paths.firstObject ?: NSTemporaryDirectory();
}

- (UIViewController *)resolvePresenter {
    UIViewController *base = self.presentingViewController;
    while (base.presentedViewController != nil) {
        base = base.presentedViewController;
    }
    return base;
}

- (NSString *)sanitizeName:(NSString *)name {
    NSCharacterSet *invalid =
            [NSCharacterSet characterSetWithCharactersInString:@"\\/:*?\"<>|"];
    NSMutableString *output = [NSMutableString stringWithCapacity:name.length];
    for (NSUInteger index = 0; index < name.length; ++index) {
        unichar character = [name characterAtIndex:index];
        [output appendString:[invalid characterIsMember:character]
                ? @"_"
                : [NSString stringWithFormat:@"%C", character]];
    }
    return output.length > 0 ? output : @"image";
}

- (NSDictionary *)parseArgs:(NSString *)args {
    if (args.length == 0) return @{};
    NSData *data = [args dataUsingEncoding:NSUTF8StringEncoding];
    if (data == nil) return nil;
    id value = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    return [value isKindOfClass:[NSDictionary class]] ? value : nil;
}

- (NSString *)jsonString:(NSDictionary *)object {
    NSData *data = [NSJSONSerialization dataWithJSONObject:object options:0 error:nil];
    return data ? [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] : nil;
}

@end
