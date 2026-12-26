package net.chentong.leaf.app;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;

import net.chentong.leaf.android.LeafView;
import net.chentong.leaf.android.PluginRegistry;
import net.chentong.leaf.android.plugin.audioplayer.AudioPlayerPlugin;
import net.chentong.leaf.android.plugin.filepicker.FilePickerPlugin;
import net.chentong.leaf.android.plugin.imagepicker.ImagePickerPlugin;
import net.chentong.leaf.android.plugin.imagethumbnail.ImageThumbnailPlugin;
import net.chentong.leaf.android.plugin.i18n.I18nPlugin;
import net.chentong.leaf.android.plugin.localtime.LocalTimePlugin;
import net.chentong.leaf.android.plugin.pathprovider.PathProviderPlugin;

public class MainActivity extends Activity {
    private LeafView leafView;
    private FilePickerPlugin filePickerPlugin;
    private ImagePickerPlugin imagePickerPlugin;
    private ImageThumbnailPlugin imageThumbnailPlugin;
    private PathProviderPlugin pathProviderPlugin;
    private AudioPlayerPlugin audioPlayerPlugin;
    private I18nPlugin i18nPlugin;
    private LocalTimePlugin localTimePlugin;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        filePickerPlugin = new FilePickerPlugin(this);
        imagePickerPlugin = new ImagePickerPlugin(this);
        imageThumbnailPlugin = new ImageThumbnailPlugin(this);
        pathProviderPlugin = new PathProviderPlugin(this);
        audioPlayerPlugin = new AudioPlayerPlugin(this);
        i18nPlugin = new I18nPlugin(this);
        localTimePlugin = new LocalTimePlugin();
        PluginRegistry.getInstance().register(filePickerPlugin);
        PluginRegistry.getInstance().register(imagePickerPlugin);
        PluginRegistry.getInstance().register(imageThumbnailPlugin);
        PluginRegistry.getInstance().register(pathProviderPlugin);
        PluginRegistry.getInstance().register(audioPlayerPlugin);
        PluginRegistry.getInstance().register(i18nPlugin);
        PluginRegistry.getInstance().register(localTimePlugin);

        leafView = new LeafView(this);
        setContentView(leafView);
    }

    @Override
    public void onBackPressed() {
        if (leafView != null && leafView.pop()) {
            return;
        }
        super.onBackPressed();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (filePickerPlugin != null && filePickerPlugin.onActivityResult(requestCode, resultCode, data)) {
            return;
        }
        if (imagePickerPlugin != null && imagePickerPlugin.onActivityResult(requestCode, resultCode, data)) {
            return;
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (leafView != null) {
            leafView.onResume();
        }
    }

    @Override
    protected void onPause() {
        if (leafView != null) {
            leafView.onPause();
        }
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        if (audioPlayerPlugin != null) {
            audioPlayerPlugin.release();
            audioPlayerPlugin = null;
        }
        if (imageThumbnailPlugin != null) {
            imageThumbnailPlugin.release();
            imageThumbnailPlugin = null;
        }
        PluginRegistry.getInstance().clear();
        super.onDestroy();
    }
}
