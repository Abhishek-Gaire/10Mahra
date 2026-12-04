package com.nepalimahra.game;

import android.Manifest;
import android.app.Activity;
import android.content.pm.PackageManager;
import android.graphics.ImageFormat;
import android.graphics.Matrix;
import android.graphics.SurfaceTexture;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.Image;
import android.media.ImageReader;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Size;
import android.view.Gravity;
import android.view.Surface;
import android.view.TextureView;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;

import com.google.zxing.BinaryBitmap;
import com.google.zxing.PlanarYUVLuminanceSource;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.qrcode.QRCodeReader;

import java.nio.ByteBuffer;
import java.util.Arrays;
import java.util.Collections;

/**
 * Join screen QR scan using the phone's own camera (Camera2). A full-screen
 * preview is overlaid on the game; frames are decoded with the ZXing QR reader.
 * C++ polls takeResult().
 */
public final class ScanHelper {
    private static final int REQ_CAMERA = 36;
    private static volatile String result;

    // Everything below is touched on the UI thread, except the reader callback.
    private static FrameLayout overlay;
    private static TextureView preview;
    private static CameraDevice camera;
    private static CameraCaptureSession session;
    private static ImageReader reader;
    private static HandlerThread thread;
    private static Handler handler;
    private static volatile boolean busy;

    private ScanHelper() {}

    /** Opens the scanner (asking for camera permission first); false if impossible. */
    public static boolean start(final Activity activity) {
        if (!activity.getPackageManager().hasSystemFeature(PackageManager.FEATURE_CAMERA_ANY))
            return false;
        if (activity.checkSelfPermission(Manifest.permission.CAMERA)
                != PackageManager.PERMISSION_GRANTED) {
            activity.requestPermissions(new String[] { Manifest.permission.CAMERA }, REQ_CAMERA);
            return true;   // GameActivity forwards the answer to onPermissionResult()
        }
        activity.runOnUiThread(() -> show(activity));
        return true;
    }

    /** Called from GameActivity.onRequestPermissionsResult(). */
    public static void onPermissionResult(Activity activity, int code, int[] grants) {
        if (code != REQ_CAMERA) return;
        if (grants.length > 0 && grants[0] == PackageManager.PERMISSION_GRANTED)
            activity.runOnUiThread(() -> show(activity));
    }

    /** A mahra://join link opened from outside (phone Scanner app) joins like a scan. */
    public static void offer(String text) {
        if (text != null) result = text;
    }

    /** Returns the scanned text once, then null until the next scan. */
    public static String takeResult() {
        String r = result;
        result = null;
        return r;
    }

    // ── UI ──────────────────────────────────────────────────────────────
    private static void show(Activity activity) {
        if (overlay != null) return;
        ViewGroup decor = (ViewGroup) activity.getWindow().getDecorView();
        overlay = new FrameLayout(activity);
        overlay.setBackgroundColor(0xFF000000);
        overlay.setClickable(true);   // swallow touches meant for the game underneath

        preview = new TextureView(activity);
        overlay.addView(preview, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        Button cancel = new Button(activity);
        cancel.setText(android.R.string.cancel);
        cancel.setOnClickListener(v -> stop(activity));
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.START);
        lp.setMargins(32, 32, 0, 0);
        overlay.addView(cancel, lp);
        decor.addView(overlay, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        thread = new HandlerThread("qr-scan");
        thread.start();
        handler = new Handler(thread.getLooper());
        busy = false;

        if (preview.isAvailable()) openCamera(activity);
        else preview.setSurfaceTextureListener(new TextureView.SurfaceTextureListener() {
            @Override public void onSurfaceTextureAvailable(SurfaceTexture s, int w, int h) {
                openCamera(activity);
            }
            @Override public void onSurfaceTextureSizeChanged(SurfaceTexture s, int w, int h) {}
            @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture s) { return true; }
            @Override public void onSurfaceTextureUpdated(SurfaceTexture s) {}
        });
    }

    private static void stop(Activity activity) {
        activity.runOnUiThread(() -> {
            if (session != null) { session.close(); session = null; }
            if (camera != null) { camera.close(); camera = null; }
            if (reader != null) { reader.close(); reader = null; }
            if (thread != null) { thread.quitSafely(); thread = null; handler = null; }
            if (overlay != null) {
                ((ViewGroup) overlay.getParent()).removeView(overlay);
                overlay = null;
                preview = null;
            }
        });
    }

    // ── Camera2 ─────────────────────────────────────────────────────────
    private static Size pick(Size[] sizes, int w, int h) {
        Size best = sizes[0];
        long bestScore = Long.MAX_VALUE;
        for (Size s : sizes) {
            long score = Math.abs((long) s.getWidth() * s.getHeight() - (long) w * h)
                    + Math.abs(s.getWidth() * h - s.getHeight() * w) * 100L;   // prefer same aspect
            if (score < bestScore) { bestScore = score; best = s; }
        }
        return best;
    }

    private static void openCamera(final Activity activity) {
        try {
            CameraManager mgr = (CameraManager) activity.getSystemService(Activity.CAMERA_SERVICE);
            String id = null;
            CameraCharacteristics cc = null;
            for (String cid : mgr.getCameraIdList()) {
                CameraCharacteristics c = mgr.getCameraCharacteristics(cid);
                Integer facing = c.get(CameraCharacteristics.LENS_FACING);
                if (facing != null && facing == CameraCharacteristics.LENS_FACING_BACK) {
                    id = cid; cc = c; break;
                }
            }
            if (id == null) { stop(activity); return; }
            StreamConfigurationMap map = cc.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
            final Size size = pick(map.getOutputSizes(SurfaceTexture.class), 1280, 720);
            Size rs = pick(map.getOutputSizes(ImageFormat.YUV_420_888), size.getWidth(), size.getHeight());
            reader = ImageReader.newInstance(rs.getWidth(), rs.getHeight(), ImageFormat.YUV_420_888, 2);
            reader.setOnImageAvailableListener(r -> decode(activity, r), handler);

            // Landscape-reverse needs the preview turned 180 degrees.
            if (activity.getWindowManager().getDefaultDisplay().getRotation() == Surface.ROTATION_270) {
                Matrix m = new Matrix();
                m.postRotate(180, preview.getWidth() / 2f, preview.getHeight() / 2f);
                preview.setTransform(m);
            }

            mgr.openCamera(id, new CameraDevice.StateCallback() {
                @Override public void onOpened(CameraDevice cam) {
                    camera = cam;
                    startSession(activity, cam, size);
                }
                @Override public void onDisconnected(CameraDevice cam) { stop(activity); }
                @Override public void onError(CameraDevice cam, int err) { stop(activity); }
            }, handler);
        } catch (CameraAccessException | SecurityException | NullPointerException e) {
            stop(activity);
        }
    }

    private static void startSession(final Activity activity, CameraDevice cam, Size size) {
        try {
            SurfaceTexture tex = preview.getSurfaceTexture();
            tex.setDefaultBufferSize(size.getWidth(), size.getHeight());
            final Surface previewSurface = new Surface(tex);
            final Surface readerSurface = reader.getSurface();
            final CaptureRequest.Builder req = cam.createCaptureRequest(CameraDevice.TEMPLATE_PREVIEW);
            req.addTarget(previewSurface);
            req.addTarget(readerSurface);
            req.set(CaptureRequest.CONTROL_AF_MODE,
                    CaptureRequest.CONTROL_AF_MODE_CONTINUOUS_PICTURE);
            cam.createCaptureSession(Arrays.asList(previewSurface, readerSurface),
                    new CameraCaptureSession.StateCallback() {
                        @Override public void onConfigured(CameraCaptureSession s) {
                            session = s;
                            try { s.setRepeatingRequest(req.build(), null, handler); }
                            catch (CameraAccessException | IllegalStateException e) { stop(activity); }
                        }
                        @Override public void onConfigureFailed(CameraCaptureSession s) { stop(activity); }
                    }, handler);
        } catch (CameraAccessException | IllegalStateException e) {
            stop(activity);
        }
    }

    // ── Decode (background thread) ──────────────────────────────────────
    private static void decode(Activity activity, ImageReader r) {
        Image img = r.acquireLatestImage();
        if (img == null) return;
        try {
            if (busy || result != null) return;
            busy = true;
            Image.Plane y = img.getPlanes()[0];   // luminance is all a QR code needs
            ByteBuffer buf = y.getBuffer();
            int rowStride = y.getRowStride(), w = img.getWidth(), h = img.getHeight();
            byte[] data = new byte[buf.remaining()];
            buf.get(data);
            PlanarYUVLuminanceSource src = new PlanarYUVLuminanceSource(
                    data, rowStride, Math.min(h, data.length / rowStride), 0, 0, w,
                    Math.min(h, data.length / rowStride), false);
            try {
                String text = new QRCodeReader()
                        .decode(new BinaryBitmap(new HybridBinarizer(src))).getText();
                result = text;
                stop(activity);
            } catch (Exception notFound) {
                // no QR in this frame; keep scanning
            }
        } finally {
            busy = false;
            img.close();
        }
    }
}
