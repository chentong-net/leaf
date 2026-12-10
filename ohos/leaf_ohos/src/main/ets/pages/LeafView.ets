import { display } from '@kit.ArkUI';
import {
  clearTextInputFocus as clearEngineTextInputFocus,
  dispatchTextInputDelta,
  getTextInputFocusRevision,
  initEngine,
  registerPluginDispatcher
} from 'libleaf_ohos.so';
import { PluginDispatcher } from '../plugin/PluginDispatcher';

@Component
export struct LeafView {
  private xComponentId: string = 'leaf_xcomponent';
  private imeControlId: string = 'leaf_ime_input';
  private isEngineInitialized: boolean = false;
  private isPluginBridgeInitialized: boolean = false;
  private textAreaController: TextAreaController = new TextAreaController();
  private focusPollTimer: number = -1;
  private lastTextInputFocusRevision: number = 0;
  private previousImeValue: string = '';
  private suppressImeChange: boolean = false;
  @State private imeValue: string = '';

  private startFocusPolling(): void {
    if (this.focusPollTimer >= 0) {
      return;
    }
    this.focusPollTimer = setInterval(() => {
      this.syncTextInputFocus();
    }, 50);
  }

  private stopFocusPolling(): void {
    if (this.focusPollTimer < 0) {
      return;
    }
    clearInterval(this.focusPollTimer);
    this.focusPollTimer = -1;
  }

  private resetImeBuffer(): void {
    this.suppressImeChange = true;
    this.previousImeValue = '';
    this.imeValue = '';
    setTimeout(() => {
      this.suppressImeChange = false;
    }, 0);
  }

  private syncTextInputFocus(): void {
    const revision = getTextInputFocusRevision();
    if (revision === this.lastTextInputFocusRevision) {
      return;
    }

    this.lastTextInputFocusRevision = revision;
    this.resetImeBuffer();
    this.textAreaController.stopEditing();
    if (revision === 0) {
      return;
    }

    setTimeout(() => {
      this.getUIContext().getFocusController().requestFocus(this.imeControlId);
    }, 0);
  }

  private handleImeChange(value: string): void {
    if (this.suppressImeChange) {
      return;
    }
    dispatchTextInputDelta(this.previousImeValue, value);
    this.previousImeValue = value;
    this.imeValue = value;
  }

  aboutToDisappear(): void {
    this.stopFocusPolling();
    clearEngineTextInputFocus();
  }

  build() {
    Stack() {
      XComponent({
        id: this.xComponentId,
        type: XComponentType.SURFACE, // 必须是 Surface 以获得 OpenGL 环境
        libraryname: 'leaf_ohos' // 对应 CMakeLists.txt 里的 target 名字
      })
        .onLoad((context: object) => {
          if (!this.isEngineInitialized) {
            const hostContext = this.getUIContext().getHostContext();
            if (!hostContext) {
              return;
            }
            const resMgr = hostContext.resourceManager;
            let displayClass = display.getDefaultDisplaySync();
            let density = displayClass.densityPixels;

            // 初始化引擎
            initEngine(resMgr, density);

            if (!this.isPluginBridgeInitialized) {
              const dispatcher = PluginDispatcher.getInstance();
              registerPluginDispatcher((method: string, requestId: number, args: string) => {
                dispatcher.dispatch(method, requestId, args);
              });
              this.isPluginBridgeInitialized = true;
            }

            this.isEngineInitialized = true;
            this.startFocusPolling();
            console.log('[Leaf]: Engine initialized, render thread should be running.');
          }
        })
        .onDestroy(() => {
          this.stopFocusPolling();
          clearEngineTextInputFocus();
          this.isEngineInitialized = false;
          this.isPluginBridgeInitialized = false;
        })
        .width('100%')
        .height('100%')

      TextArea({
        text: this.imeValue,
        controller: this.textAreaController
      })
        .id(this.imeControlId)
        .width(1)
        .height(1)
        .position({ x: 0, y: 0 })
        .opacity(0.01)
        .backgroundColor(Color.Transparent)
        .fontColor(Color.Transparent)
        .caretColor(Color.Transparent)
        .hitTestBehavior(HitTestMode.None)
        .onChange((value: string) => {
          this.handleImeChange(value);
        })
    }
  }
}
