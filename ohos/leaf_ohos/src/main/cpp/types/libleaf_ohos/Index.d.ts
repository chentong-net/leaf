export const initEngine: (resMgr: any, density: number) => void;
export const registerPluginDispatcher: (
  callback: (method: string, requestId: number, args: string) => void
) => void;
export const notifyPluginResult: (
  requestId: number,
  ok: boolean,
  code: number,
  canceled: boolean,
  data: string,
  error: string
) => void;
export const getTextInputFocusRevision: () => number;
export const clearTextInputFocus: () => void;
export const dispatchTextInputDelta: (
  previousText: string,
  nextText: string
) => void;
export const dispatchTextInputKey: (
  type: number,
  keyCode: number,
  modifiers: number,
  repeat: boolean
) => void;
export const pop: () => boolean;
