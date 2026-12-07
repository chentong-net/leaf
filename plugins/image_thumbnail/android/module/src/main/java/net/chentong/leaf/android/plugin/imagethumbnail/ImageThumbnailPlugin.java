package net.chentong.leaf.android.plugin.imagethumbnail;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Matrix;
import android.media.ExifInterface;

import net.chentong.leaf.android.plugin.LeafPlugin;

import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Generates a temporary thumbnail from a local image path using Android's
 * bitmap decoder and encoder.
 */
public final class ImageThumbnailPlugin implements LeafPlugin {
    private final Activity activity;
    private final ExecutorService executor = Executors.newSingleThreadExecutor();

    public ImageThumbnailPlugin(Activity activity) {
        this.activity = activity;
    }

    @Override
    public String pluginName() {
        return "ImageThumbnailPlugin";
    }

    @Override
    public boolean canHandle(String method) {
        return "image_thumbnail.create".equals(method)
            || "image_thumbnail.release".equals(method);
    }

    @Override
    public void onMethodCall(LeafMethodCall call, Result result) {
        if ("image_thumbnail.create".equals(call.getMethod())) {
            handleCreate(call, result);
            return;
        }
        if ("image_thumbnail.release".equals(call.getMethod())) {
            handleRelease(call, result);
            return;
        }
        result.error(call.getRequestId(), -404, "method_not_implemented", false);
    }

    public void release() {
        executor.shutdownNow();
    }

    private void handleCreate(LeafMethodCall call, Result result) {
        executor.execute(() -> {
            try {
                JSONObject args = new JSONObject(call.getArgs());
                String sourcePath = args.getString("sourcePath");
                int maxWidth = Math.max(1, args.optInt("maxWidth", 256));
                int maxHeight = Math.max(1, args.optInt("maxHeight", 256));
                boolean allowUpscale = args.optBoolean("allowUpscale", false);
                boolean applyOrientation = args.optBoolean("applyOrientation", true);
                boolean jpeg = "jpeg".equals(args.optString("format", "png"));
                int quality = Math.max(1, Math.min(100, args.optInt("quality", 85)));

                Bitmap decoded = decodeOriented(sourcePath, applyOrientation);
                if (decoded == null) {
                    result.error(call.getRequestId(), -2, "decode_failed", false);
                    return;
                }
                float scale = Math.min(
                    maxWidth / (float) decoded.getWidth(),
                    maxHeight / (float) decoded.getHeight()
                );
                if (!allowUpscale) scale = Math.min(scale, 1.0f);
                scale = Math.max(scale, 0.0001f);
                int targetWidth = Math.max(1, Math.round(decoded.getWidth() * scale));
                int targetHeight = Math.max(1, Math.round(decoded.getHeight() * scale));
                Bitmap scaled = Bitmap.createScaledBitmap(
                    decoded,
                    targetWidth,
                    targetHeight,
                    true
                );
                if (scaled != decoded) decoded.recycle();

                Bitmap encodedBitmap = scaled;
                if (jpeg) {
                    encodedBitmap = Bitmap.createBitmap(
                        targetWidth,
                        targetHeight,
                        Bitmap.Config.ARGB_8888
                    );
                    Canvas canvas = new Canvas(encodedBitmap);
                    canvas.drawColor(Color.WHITE);
                    canvas.drawBitmap(scaled, 0, 0, null);
                    scaled.recycle();
                }

                File root = new File(activity.getCacheDir(), "leaf/image_thumbnail");
                if (!root.exists() && !root.mkdirs()) {
                    encodedBitmap.recycle();
                    result.error(call.getRequestId(), -3, "temporary_file_failed", false);
                    return;
                }
                String extension = jpeg ? "jpg" : "png";
                File output = new File(
                    root,
                    "it_" + UUID.randomUUID().toString().replace("-", "") + "." + extension
                );
                try (FileOutputStream stream = new FileOutputStream(output)) {
                    Bitmap.CompressFormat format = jpeg
                        ? Bitmap.CompressFormat.JPEG
                        : Bitmap.CompressFormat.PNG;
                    if (!encodedBitmap.compress(format, quality, stream)) {
                        throw new IllegalStateException("encode_failed");
                    }
                } finally {
                    encodedBitmap.recycle();
                }

                JSONObject payload = new JSONObject();
                payload.put("path", output.getAbsolutePath());
                payload.put("width", targetWidth);
                payload.put("height", targetHeight);
                activity.runOnUiThread(() ->
                    result.success(call.getRequestId(), payload.toString())
                );
            } catch (Throwable throwable) {
                activity.runOnUiThread(() -> result.error(
                    call.getRequestId(),
                    -2,
                    throwable.getMessage() == null ? "thumbnail_failed" : throwable.getMessage(),
                    false
                ));
            }
        });
    }

    private Bitmap decodeOriented(String path, boolean applyOrientation) {
        BitmapFactory.Options bounds = new BitmapFactory.Options();
        bounds.inJustDecodeBounds = true;
        BitmapFactory.decodeFile(path, bounds);
        int sampleSize = 1;
        while (bounds.outWidth / (sampleSize * 2) > 1024 ||
               bounds.outHeight / (sampleSize * 2) > 1024) {
            sampleSize *= 2;
        }
        BitmapFactory.Options options = new BitmapFactory.Options();
        options.inSampleSize = sampleSize;
        options.inPreferredConfig = Bitmap.Config.ARGB_8888;
        Bitmap bitmap = BitmapFactory.decodeFile(path, options);
        if (bitmap == null || !applyOrientation) return bitmap;

        try {
            ExifInterface exif = new ExifInterface(path);
            int orientation = exif.getAttributeInt(
                ExifInterface.TAG_ORIENTATION,
                ExifInterface.ORIENTATION_NORMAL
            );
            Matrix matrix = new Matrix();
            switch (orientation) {
                case ExifInterface.ORIENTATION_FLIP_HORIZONTAL:
                    matrix.setScale(-1, 1);
                    break;
                case ExifInterface.ORIENTATION_ROTATE_180:
                    matrix.setRotate(180);
                    break;
                case ExifInterface.ORIENTATION_FLIP_VERTICAL:
                    matrix.setScale(1, -1);
                    break;
                case ExifInterface.ORIENTATION_TRANSPOSE:
                    matrix.setRotate(90);
                    matrix.postScale(-1, 1);
                    break;
                case ExifInterface.ORIENTATION_ROTATE_90:
                    matrix.setRotate(90);
                    break;
                case ExifInterface.ORIENTATION_TRANSVERSE:
                    matrix.setRotate(-90);
                    matrix.postScale(-1, 1);
                    break;
                case ExifInterface.ORIENTATION_ROTATE_270:
                    matrix.setRotate(-90);
                    break;
                default:
                    return bitmap;
            }
            Bitmap transformed = Bitmap.createBitmap(
                bitmap,
                0,
                0,
                bitmap.getWidth(),
                bitmap.getHeight(),
                matrix,
                true
            );
            if (transformed != bitmap) bitmap.recycle();
            return transformed;
        } catch (Throwable ignored) {
            return bitmap;
        }
    }

    private void handleRelease(LeafMethodCall call, Result result) {
        try {
            JSONObject args = new JSONObject(call.getArgs());
            File file = new File(args.optString("path", ""));
            if (file.isFile()) file.delete();
            result.success(call.getRequestId(), "{}");
        } catch (Throwable throwable) {
            result.error(call.getRequestId(), -1, "invalid_args", false);
        }
    }
}
