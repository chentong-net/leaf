//
//  ViewController.m
//  App
//
//  Created by 陈桐 on 2026/2/19.
//

#import "ViewController.h"
#import <Leaf_iOS/LeafView.h>
#import <Leaf_iOS/LFPluginRegistry.h>
#import <File_Picker/FilePickerPlugin.h>
#import <Image_Picker/ImagePickerPlugin.h>
#import <Image_Thumbnail/ImageThumbnailPlugin.h>
#import <Path_Provider/PathProviderPlugin.h>
#import <I18n/I18nPlugin.h>
#import <Local_Time/LocalTimePlugin.h>
#import <Audio_Player/AudioPlayerPlugin.h>

extern void LeafPopPage(void);

@interface ViewController ()
@property (nonatomic, strong) LeafView *leafView;
@property (nonatomic, strong) FilePickerPlugin *filePickerPlugin;
@property (nonatomic, strong) ImagePickerPlugin *imagePickerPlugin;
@property (nonatomic, strong) ImageThumbnailPlugin *imageThumbnailPlugin;
@property (nonatomic, strong) PathProviderPlugin *pathProviderPlugin;
@property (nonatomic, strong) I18nPlugin *i18nPlugin;
@property (nonatomic, strong) LocalTimePlugin *localTimePlugin;
@property (nonatomic, strong) AudioPlayerPlugin *audioPlayerPlugin;

@end

@implementation ViewController

- (void)viewDidLoad {
    [super viewDidLoad];

    self.filePickerPlugin = [[FilePickerPlugin alloc] initWithPresentingViewController:self];
    self.imagePickerPlugin = [[ImagePickerPlugin alloc] initWithPresentingViewController:self];
    self.imageThumbnailPlugin = [[ImageThumbnailPlugin alloc] init];
    self.pathProviderPlugin = [[PathProviderPlugin alloc] init];
    self.i18nPlugin = [[I18nPlugin alloc] init];
    self.localTimePlugin = [[LocalTimePlugin alloc] init];
    self.audioPlayerPlugin = [[AudioPlayerPlugin alloc] init];
    [[LFPluginRegistry sharedInstance] registerPlugin:self.filePickerPlugin];
    [[LFPluginRegistry sharedInstance] registerPlugin:self.imagePickerPlugin];
    [[LFPluginRegistry sharedInstance] registerPlugin:self.imageThumbnailPlugin];
    [[LFPluginRegistry sharedInstance] registerPlugin:self.pathProviderPlugin];
    [[LFPluginRegistry sharedInstance] registerPlugin:self.i18nPlugin];
    [[LFPluginRegistry sharedInstance] registerPlugin:self.localTimePlugin];
    [[LFPluginRegistry sharedInstance] registerPlugin:self.audioPlayerPlugin];

    self.leafView = [[LeafView alloc] initWithFrame:CGRectZero];
    self.leafView.translatesAutoresizingMaskIntoConstraints = NO;
    __weak typeof(self) weakSelf = self;
    self.leafView.onEngineReady = ^{
        NSLog(@"Leaf engine ready in %@", NSStringFromClass([weakSelf class]));
    };

    [self.view addSubview:self.leafView];
    UILayoutGuide *safe = self.view.safeAreaLayoutGuide;
    UILayoutGuide *keyboard = self.view.keyboardLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [self.leafView.topAnchor constraintEqualToAnchor:safe.topAnchor],
        [self.leafView.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
        [self.leafView.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
        [self.leafView.bottomAnchor constraintEqualToAnchor:keyboard.topAnchor]
    ]];

    UIScreenEdgePanGestureRecognizer *backGesture =
            [[UIScreenEdgePanGestureRecognizer alloc]
                    initWithTarget:self
                            action:@selector(handleBackGesture:)];
    backGesture.edges = UIRectEdgeLeft;
    backGesture.maximumNumberOfTouches = 1;
    backGesture.cancelsTouchesInView = YES;
    [self.view addGestureRecognizer:backGesture];
}

- (void)handleBackGesture:(UIScreenEdgePanGestureRecognizer *)gestureRecognizer {
    if (gestureRecognizer.state != UIGestureRecognizerStateEnded) {
        return;
    }

    CGPoint translation = [gestureRecognizer translationInView:self.view];
    CGPoint velocity = [gestureRecognizer velocityInView:self.view];
    if (translation.x > 60.0 || velocity.x > 300.0) {
        LeafPopPage();
    }
}

- (void)dealloc {
    [[LFPluginRegistry sharedInstance] unregisterPlugin:@"FilePickerPlugin"];
    [[LFPluginRegistry sharedInstance] unregisterPlugin:@"ImagePickerPlugin"];
    [[LFPluginRegistry sharedInstance] unregisterPlugin:@"ImageThumbnailPlugin"];
    [[LFPluginRegistry sharedInstance] unregisterPlugin:@"PathProviderPlugin"];
    [[LFPluginRegistry sharedInstance] unregisterPlugin:@"I18nPlugin"];
    [[LFPluginRegistry sharedInstance] unregisterPlugin:@"LocalTimePlugin"];
    [[LFPluginRegistry sharedInstance] unregisterPlugin:@"AudioPlayerPlugin"];
}

- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];
    [self.leafView startRendering];
}

- (void)viewWillDisappear:(BOOL)animated {
    [self.leafView stopRendering];
    [super viewWillDisappear:animated];
}

@end
