import { BusinessError } from '@kit.BasicServicesKit';
import { http } from '@kit.NetworkKit';
import { LeafMethodCall, LeafPlugin, LeafResult } from 'leaf_ohos';

interface KodaHttpRequest {
  method: string;
  url: string;
  headers: Record<string, string>;
  body: string;
  connectTimeout: number;
  readTimeout: number;
  followRedirects: boolean;
  verifyTls: boolean;
  maxResponseBytes: number;
}

interface KodaHttpResponse {
  status: number;
  headers: Record<string, string>;
  body: string;
}

const REQUEST_ERROR_HTTP = -520;
const REQUEST_ERROR_SERIALIZE = -500;

export class KodaHttpClientPlugin implements LeafPlugin {
  pluginName(): string {
    return 'KodaHttpClientPlugin';
  }

  canHandle(method: string): boolean {
    return method === 'http_client.request';
  }

  onMethodCall(call: LeafMethodCall, result: LeafResult): void {
    this.execute(call, result).catch((error: BusinessError) => {
      result.error(
        call.requestId,
        typeof error.code === 'number' ? error.code : REQUEST_ERROR_HTTP,
        error.message ? error.message : 'OHOS HTTP 请求失败',
        false
      );
    });
  }

  private async execute(call: LeafMethodCall, result: LeafResult): Promise<void> {
    const request = JSON.parse(call.args) as KodaHttpRequest;
    const client = http.createHttp();
    try {
      const options: http.HttpRequestOptions = {
        method: request.method as http.RequestMethod,
        header: request.headers,
        extraData: request.body.length > 0 ? request.body : undefined,
        connectTimeout: request.connectTimeout,
        readTimeout: request.readTimeout,
        usingCache: false,
        expectDataType: http.HttpDataType.STRING,
        maxRedirects: request.followRedirects ? 10 : 0,
        remoteValidation: request.verifyTls ? 'system' : 'skip'
      };
      const response = await client.request(request.url, options);
      const body = typeof response.result === 'string'
        ? response.result
        : JSON.stringify(response.result);
      if (request.maxResponseBytes > 0 && body.length > request.maxResponseBytes) {
        result.error(call.requestId, 2300063, 'HTTP 响应超过大小上限', false);
        return;
      }

      const headers: Record<string, string> = {};
      const responseHeaders = response.header as Record<string, Object>;
      for (const key of Object.keys(responseHeaders)) {
        headers[key] = String(responseHeaders[key]);
      }
      const payload: KodaHttpResponse = {
        status: response.responseCode as number,
        headers: headers,
        body: body
      };
      try {
        result.success(call.requestId, JSON.stringify(payload));
      } catch (_error) {
        result.error(call.requestId, REQUEST_ERROR_SERIALIZE, 'serialize_result_failed', false);
      }
    } finally {
      client.destroy();
    }
  }
}
