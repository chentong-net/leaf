#ifndef IMAGE_PICKER_LEAF_PLUGIN_IMAGEPICKERPLUGIN_H
#define IMAGE_PICKER_LEAF_PLUGIN_IMAGEPICKERPLUGIN_H

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <PhotosUI/PhotosUI.h>
#import <Leaf_Plugin/LeafPlugin.h>

NS_ASSUME_NONNULL_BEGIN

@interface ImagePickerPlugin : NSObject <LeafPlugin, PHPickerViewControllerDelegate>

- (instancetype)initWithPresentingViewController:(UIViewController *)presentingViewController
    NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

@end

NS_ASSUME_NONNULL_END

#endif // IMAGE_PICKER_LEAF_PLUGIN_IMAGEPICKERPLUGIN_H
