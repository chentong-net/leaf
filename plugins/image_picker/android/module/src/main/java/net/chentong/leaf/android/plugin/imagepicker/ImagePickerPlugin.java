package net.chentong.leaf.android.plugin.imagepicker;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.MediaStore;
import android.provider.OpenableColumns;
import android.webkit.MimeTypeMap;

import net.chentong.leaf.android.plugin.LeafPlugin;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.UUID;

/**
 * Opens the platform photo-library picker and materializes selected images in
 * the application cache. Thumbnail generation and application policies are
 * intentionally outside this plugin.
 */
public final class ImagePickerPlugin implements LeafPlugin {
    private static final int REQUEST_CODE_PICK = 47031;

    private final Activity activity;
    private PendingPick pendingPick;

    public ImagePickerPlugin(Activity activity) {
        this.activity = activity;
    }

    @Override
    public String pluginName() {
        return "ImagePickerPlugin";
    }

    @Override
    public boolean canHandle(String method) {
        return "image_picker.pick".equals(method)
            || "image_picker.release".equals(method);
    }

    @Override
    public void onMethodCall(LeafMethodCall call, Result result) {
        if ("image_picker.pick".equals(call.getMethod())) {
            handlePick(call, result);
            return;
        }
        if ("image_picker.release".equals(call.getMethod())) {
            handleRelease(call, result);
            return;
        }
        result.error(call.getRequestId(), -404, "method_not_implemented", false);
    }

    public boolean onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode != REQUEST_CODE_PICK) {
            return false;
        }
        PendingPick pending = pendingPick;
        pendingPick = null;
        if (pending == null) {
            return true;
        }
        if (resultCode != Activity.RESULT_OK || data == null) {
            pending.result.error(pending.requestId, 0, "canceled", true);
            return true;
        }

        List<Uri> uris = selectedUris(data);
        if (uris.isEmpty()) {
            pending.result.error(pending.requestId, 0, "canceled", true);
            return true;
        }

        try {
            String selectionID = "ip_" + UUID.randomUUID().toString().replace("-", "");
            File directory = new File(
                new File(activity.getCacheDir(), "leaf/image_picker"),
                selectionID
            );
            if (!directory.exists() && !directory.mkdirs()) {
                throw new IllegalStateException("temporary_file_failed");
            }

            JSONArray images = new JSONArray();
            for (int index = 0; index < uris.size(); index++) {
                JSONObject image = importImage(uris.get(index), directory, index);
                if (image != null) images.put(image);
            }
            if (images.length() == 0) {
                deleteRecursively(directory);
                pending.result.error(pending.requestId, -3, "import_failed", false);
                return true;
            }

            JSONObject payload = new JSONObject();
            payload.put("selectionID", selectionID);
            payload.put("images", images);
            pending.result.success(pending.requestId, payload.toString());
        } catch (Throwable throwable) {
            pending.result.error(
                pending.requestId,
                -3,
                throwable.getMessage() == null ? "import_failed" : throwable.getMessage(),
                false
            );
        }
        return true;
    }

    private void handlePick(LeafMethodCall call, Result result) {
        if (pendingPick != null) {
            result.error(call.getRequestId(), -11, "pick_in_progress", false);
            return;
        }

        int maxSelection = 1;
        try {
            JSONObject args = call.getArgs().isEmpty()
                ? new JSONObject()
                : new JSONObject(call.getArgs());
            maxSelection = Math.max(1, args.optInt("maxSelection", 1));
        } catch (Throwable throwable) {
            result.error(call.getRequestId(), -1, "invalid_args", false);
            return;
        }

        PendingPick pending = new PendingPick();
        pending.requestId = call.getRequestId();
        pending.maxSelection = maxSelection;
        pending.result = result;
        pendingPick = pending;
        final int selectionCount = maxSelection;

        activity.runOnUiThread(() -> {
            try {
                Intent intent;
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                    intent = new Intent(MediaStore.ACTION_PICK_IMAGES);
                    intent.setType("image/*");
                    intent.putExtra(MediaStore.EXTRA_PICK_IMAGES_MAX, selectionCount);
                    if (selectionCount > 1) {
                        intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
                    }
                } else {
                    intent = new Intent(Intent.ACTION_GET_CONTENT);
                    intent.addCategory(Intent.CATEGORY_OPENABLE);
                    intent.setType("image/*");
                    intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, selectionCount > 1);
                }
                activity.startActivityForResult(intent, REQUEST_CODE_PICK);
            } catch (Throwable throwable) {
                pendingPick = null;
                result.error(pending.requestId, -12, "open_picker_failed", false);
            }
        });
    }

    private void handleRelease(LeafMethodCall call, Result result) {
        try {
            JSONObject args = new JSONObject(call.getArgs());
            String selectionID = args.optString("selectionID", "");
            if (!selectionID.isEmpty()) {
                deleteRecursively(new File(
                    new File(activity.getCacheDir(), "leaf/image_picker"),
                    selectionID
                ));
            }
            result.success(call.getRequestId(), "{}");
        } catch (Throwable throwable) {
            result.error(call.getRequestId(), -1, "invalid_args", false);
        }
    }

    private List<Uri> selectedUris(Intent data) {
        List<Uri> uris = new ArrayList<>();
        if (data.getClipData() != null) {
            for (int index = 0; index < data.getClipData().getItemCount(); index++) {
                Uri uri = data.getClipData().getItemAt(index).getUri();
                if (uri != null) uris.add(uri);
            }
        } else if (data.getData() != null) {
            uris.add(data.getData());
        }
        return uris;
    }

    private JSONObject importImage(Uri uri, File directory, int index) throws Exception {
        String name = queryDisplayName(uri);
        if (name == null || name.isEmpty()) name = "image_" + index;
        String mimeType = activity.getContentResolver().getType(uri);
        if (mimeType == null) mimeType = "";

        String extension = MimeTypeMap.getSingleton().getExtensionFromMimeType(mimeType);
        if (extension == null || extension.isEmpty()) {
            int dot = name.lastIndexOf('.');
            extension = dot >= 0 && dot + 1 < name.length()
                ? name.substring(dot + 1)
                : "img";
        }
        String targetName = index + "_" + sanitizeName(name);
        if (!targetName.toLowerCase().endsWith("." + extension.toLowerCase())) {
            targetName += "." + extension;
        }
        File target = new File(directory, targetName);
        try (InputStream input = activity.getContentResolver().openInputStream(uri);
             OutputStream output = new FileOutputStream(target)) {
            if (input == null) throw new IllegalStateException("open_input_failed");
            byte[] buffer = new byte[8192];
            int count;
            while ((count = input.read(buffer)) >= 0) {
                if (count > 0) output.write(buffer, 0, count);
            }
            output.flush();
        }

        BitmapFactory.Options bounds = new BitmapFactory.Options();
        bounds.inJustDecodeBounds = true;
        BitmapFactory.decodeFile(target.getAbsolutePath(), bounds);

        JSONObject image = new JSONObject();
        image.put("path", target.getAbsolutePath());
        image.put("name", name);
        image.put("mimeType", mimeType);
        image.put("size", target.length());
        image.put("width", Math.max(0, bounds.outWidth));
        image.put("height", Math.max(0, bounds.outHeight));
        return image;
    }

    private String queryDisplayName(Uri uri) {
        try (Cursor cursor = activity.getContentResolver().query(
            uri,
            new String[]{OpenableColumns.DISPLAY_NAME},
            null,
            null,
            null
        )) {
            if (cursor != null && cursor.moveToFirst()) {
                int index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                return index >= 0 ? cursor.getString(index) : null;
            }
        } catch (Throwable ignored) {
        }
        return null;
    }

    private String sanitizeName(String name) {
        return name.replaceAll("[\\\\/:*?\"<>|]", "_");
    }

    private void deleteRecursively(File file) {
        if (file == null || !file.exists()) return;
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) deleteRecursively(child);
        }
        file.delete();
    }

    private static final class PendingPick {
        int requestId;
        int maxSelection;
        Result result;
    }
}
