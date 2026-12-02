package net.chentong.leaf.android.plugin.httpclient;

import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.ConnectException;
import java.net.HttpURLConnection;
import java.net.NoRouteToHostException;
import java.net.ProtocolException;
import java.net.SocketException;
import java.net.SocketTimeoutException;
import java.net.URL;
import java.net.UnknownHostException;
import java.security.cert.CertificateException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;

import javax.net.ssl.SSLException;

public final class AndroidHttpClientBridge {
    private static final int ERROR_OK = 0;
    private static final int ERROR_CONNECTION = 1;
    private static final int ERROR_TIMEOUT = 2;
    private static final int ERROR_TLS = 3;
    private static final int ERROR_CANCELLED = 4;
    private static final int ERROR_RESPONSE_TOO_LARGE = 5;
    private static final int ERROR_PROTOCOL = 6;
    private static final int ERROR_OTHER = 7;
    private static final int READ_ERROR = -2;

    private static final Set<String> RESTRICTED_HEADERS =
            new HashSet<>(Arrays.asList(
                    "connection",
                    "content-length",
                    "expect",
                    "host",
                    "keep-alive",
                    "transfer-encoding",
                    "upgrade"));

    private static final ConcurrentHashMap<Long, RequestState> REQUESTS =
            new ConcurrentHashMap<>();

    private AndroidHttpClientBridge() {
    }

    public static int open(
            long handle,
            String method,
            String url,
            String[] headerNames,
            String[] headerValues,
            byte[] body,
            int connectTimeoutMs,
            int readTimeoutMs,
            boolean followRedirects,
            boolean keepAlive) {
        RequestState state = new RequestState();
        RequestState existing = REQUESTS.putIfAbsent(handle, state);
        if (existing != null) {
            state.fail(new IllegalStateException("HTTP request handle already exists"));
            return state.errorKind;
        }

        try {
            state.connect(
                    method,
                    url,
                    headerNames,
                    headerValues,
                    body,
                    connectTimeoutMs,
                    readTimeoutMs,
                    followRedirects,
                    keepAlive);
            return ERROR_OK;
        } catch (Throwable throwable) {
            state.fail(throwable);
            return state.errorKind;
        }
    }

    public static int status(long handle) {
        RequestState state = REQUESTS.get(handle);
        return state == null ? 0 : state.status;
    }

    public static String[] headers(long handle) {
        RequestState state = REQUESTS.get(handle);
        return state == null ? new String[0] : state.headers;
    }

    public static int read(long handle, byte[] buffer) {
        RequestState state = REQUESTS.get(handle);
        if (state == null) {
            return READ_ERROR;
        }
        try {
            InputStream stream = state.stream;
            if (stream == null) {
                return -1;
            }
            return stream.read(buffer);
        } catch (Throwable throwable) {
            state.fail(throwable);
            return READ_ERROR;
        }
    }

    public static int errorKind(long handle) {
        RequestState state = REQUESTS.get(handle);
        return state == null ? ERROR_OTHER : state.errorKind;
    }

    public static String errorMessage(long handle) {
        RequestState state = REQUESTS.get(handle);
        return state == null ? "Android HTTP request state is unavailable" : state.errorMessage;
    }

    public static void cancel(long handle) {
        RequestState state = REQUESTS.get(handle);
        if (state != null) {
            state.cancel();
        }
    }

    public static void close(long handle) {
        RequestState state = REQUESTS.remove(handle);
        if (state != null) {
            state.close();
        }
    }

    private static int classify(Throwable throwable, RequestState state) {
        if (state.cancelled) {
            return ERROR_CANCELLED;
        }
        for (Throwable current = throwable;
             current != null;
             current = current.getCause()) {
            if (current instanceof SocketTimeoutException) {
                return ERROR_TIMEOUT;
            }
            if (current instanceof SSLException ||
                    current instanceof CertificateException) {
                return ERROR_TLS;
            }
            if (current instanceof ProtocolException ||
                    current instanceof IllegalArgumentException) {
                return ERROR_PROTOCOL;
            }
            if (current instanceof UnknownHostException ||
                    current instanceof ConnectException ||
                    current instanceof NoRouteToHostException ||
                    current instanceof SocketException) {
                return ERROR_CONNECTION;
            }
            if (current instanceof IOException) {
                return ERROR_CONNECTION;
            }
        }
        return ERROR_OTHER;
    }

    private static final class RequestState {
        volatile HttpURLConnection connection;
        volatile InputStream stream;
        volatile boolean cancelled;
        volatile int status;
        volatile int errorKind = ERROR_OTHER;
        volatile String errorMessage = "";
        volatile String[] headers = new String[0];

        void connect(
                String method,
                String url,
                String[] headerNames,
                String[] headerValues,
                byte[] body,
                int connectTimeoutMs,
                int readTimeoutMs,
                boolean followRedirects,
                boolean keepAlive) throws IOException {
            URL parsed = new URL(url);
            String protocol = parsed.getProtocol();
            if (!"http".equalsIgnoreCase(protocol) &&
                    !"https".equalsIgnoreCase(protocol)) {
                throw new ProtocolException("Only HTTP and HTTPS are supported");
            }

            HttpURLConnection current =
                    (HttpURLConnection) parsed.openConnection();
            connection = current;
            current.setRequestMethod(method);
            current.setConnectTimeout(connectTimeoutMs);
            current.setReadTimeout(readTimeoutMs);
            current.setInstanceFollowRedirects(followRedirects);
            current.setUseCaches(false);
            current.setDoInput(true);

            if (!keepAlive) {
                current.setRequestProperty("Connection", "close");
            }
            if (headerNames != null && headerValues != null) {
                int count = Math.min(headerNames.length, headerValues.length);
                for (int index = 0; index < count; ++index) {
                    String name = headerNames[index];
                    String value = headerValues[index];
                    if (name == null || name.isEmpty() || value == null) {
                        continue;
                    }
                    if (RESTRICTED_HEADERS.contains(name.toLowerCase())) {
                        continue;
                    }
                    current.setRequestProperty(name, value);
                }
            }

            boolean hasBody = body != null &&
                    (body.length > 0 || "POST".equalsIgnoreCase(method));
            if (hasBody) {
                byte[] output = body == null ? new byte[0] : body;
                current.setDoOutput(true);
                current.setFixedLengthStreamingMode(output.length);
                try (OutputStream stream = current.getOutputStream()) {
                    stream.write(output);
                }
            }

            status = current.getResponseCode();
            headers = collectHeaders(current);
            if (cancelled) {
                throw new IOException("HTTP request cancelled");
            }
            stream = openResponseStream(current, status);
        }

        void fail(Throwable throwable) {
            errorKind = classify(throwable, this);
            String message = throwable.getMessage();
            String type = throwable.getClass().getSimpleName();
            errorMessage = message == null || message.isEmpty()
                    ? type
                    : type + ": " + message;
        }

        void cancel() {
            cancelled = true;
            closeStream();
            HttpURLConnection current = connection;
            if (current != null) {
                current.disconnect();
            }
        }

        void close() {
            closeStream();
            HttpURLConnection current = connection;
            if (current != null) {
                current.disconnect();
            }
        }

        private void closeStream() {
            InputStream current = stream;
            stream = null;
            if (current != null) {
                try {
                    current.close();
                } catch (IOException ignored) {
                }
            }
        }
    }

    private static InputStream openResponseStream(
            HttpURLConnection connection,
            int status) {
        if (status >= 400) {
            return connection.getErrorStream();
        }
        try {
            return connection.getInputStream();
        } catch (FileNotFoundException exception) {
            return connection.getErrorStream();
        } catch (IOException exception) {
            throw new RuntimeException(exception);
        }
    }

    private static String[] collectHeaders(HttpURLConnection connection) {
        Map<String, List<String>> fields = connection.getHeaderFields();
        if (fields == null || fields.isEmpty()) {
            return new String[0];
        }

        ArrayList<String> output = new ArrayList<>();
        for (Map.Entry<String, List<String>> entry : fields.entrySet()) {
            String name = entry.getKey();
            if (name == null || name.isEmpty()) {
                continue;
            }
            List<String> values = entry.getValue();
            if (values == null || values.isEmpty()) {
                output.add(name);
                output.add("");
                continue;
            }
            StringBuilder joined = new StringBuilder();
            for (String value : values) {
                if (value == null) {
                    continue;
                }
                if (joined.length() > 0) {
                    joined.append(", ");
                }
                joined.append(value);
            }
            output.add(name);
            output.add(joined.toString());
        }
        return output.toArray(new String[0]);
    }
}
