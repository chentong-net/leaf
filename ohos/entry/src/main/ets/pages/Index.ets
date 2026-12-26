import { FilePickerPlugin } from 'file_picker'
import { PathProviderPlugin } from 'path_provider'
import { AudioPlayerPlugin } from 'audio_player'
import { I18nPlugin } from 'i18n'
import { KeyboardAvoidMode } from '@kit.ArkUI'
import { Context } from '@kit.AbilityKit'
import { LeafView, PluginRegistry, pop } from 'leaf_ohos'
import { KodaHttpClientPlugin } from '../plugin/KodaHttpClientPlugin'

@Entry
@Component
struct Index {
  private pluginRegistered: boolean = false;

  aboutToAppear(): void {
    this.getUIContext().setKeyboardAvoidMode(KeyboardAvoidMode.RESIZE);
    if (this.pluginRegistered) {
      return;
    }
    const context = this.getUIContext().getHostContext() as Context;
    if (!context) {
      return;
    }
    PluginRegistry.getInstance().register(new FilePickerPlugin(context));
    PluginRegistry.getInstance().register(new PathProviderPlugin(context));
    PluginRegistry.getInstance().register(new AudioPlayerPlugin());
    PluginRegistry.getInstance().register(new I18nPlugin());
    PluginRegistry.getInstance().register(new KodaHttpClientPlugin());
    this.pluginRegistered = true;
  }

  onBackPress(): boolean {
    return pop();
  }

  build() {
    RelativeContainer() {
      LeafView()
        .height('100%')
        .width('100%')
    }
    .height('100%')
    .width('100%')
  }
}
