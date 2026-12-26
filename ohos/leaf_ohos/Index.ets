import { pop as nativePop } from 'libleaf_ohos.so';

export function pop(): boolean {
  return nativePop();
}

export { LeafView } from './src/main/ets/pages/LeafView';
export { PluginRegistry } from './src/main/ets/plugin/PluginRegistry';
export { PluginDispatcher } from './src/main/ets/plugin/PluginDispatcher';
export {
  LeafMethodCall,
  LeafPlugin,
  LeafResult
} from 'leaf_plugin';
