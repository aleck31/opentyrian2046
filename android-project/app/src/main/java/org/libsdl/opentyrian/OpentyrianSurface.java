package org.libsdl.opentyrian;

import android.content.Context;
import android.graphics.Matrix;
import android.util.Log;
import android.view.MotionEvent;

import org.libsdl.app.SDLSurface;

// The GPU fills at most 1920x1080 pixels a frame: a larger view gets the largest buffer of its aspect within that size,
// and the hardware compositor scales the buffer to the view. SDL reads input in buffer pixels, so touch, mouse and
// captured-pointer events are mapped from view pixels before SDL sees them.
final class OpentyrianSurface extends SDLSurface
{
    private static final String TAG = "OpentyrianSurface";
    private static final int MAX_LONG_SIDE = 1920, MAX_SHORT_SIDE = 1080;

    private final Matrix viewToBuffer = new Matrix();

    OpentyrianSurface(Context context) {
        super(context);
    }

    // The view fills its parent whatever the buffer size; SurfaceView would otherwise measure itself at the fixed size.
    @Override
    protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        setMeasuredDimension(getDefaultSize(0, widthMeasureSpec), getDefaultSize(0, heightMeasureSpec));
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        float scale = Math.min(1.0f, Math.min((float) MAX_LONG_SIDE / Math.max(w, h), (float) MAX_SHORT_SIDE / Math.min(w, h)));
        if (scale < 1.0f) {
            int width = Math.round(w * scale), height = Math.round(h * scale);
            getHolder().setFixedSize(width, height);
            viewToBuffer.setScale((float) width / w, (float) height / h);
            Log.i(TAG, "View " + w + "x" + h + ": buffer fixed at " + width + "x" + height);
        } else {
            getHolder().setSizeFromLayout();
            viewToBuffer.reset();
        }
    }

    private MotionEvent toBuffer(MotionEvent event) {
        MotionEvent mapped = MotionEvent.obtain(event);
        mapped.transform(viewToBuffer);
        return mapped;
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        MotionEvent mapped = toBuffer(event);
        boolean handled = super.dispatchTouchEvent(mapped);
        mapped.recycle();
        return handled;
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        MotionEvent mapped = toBuffer(event);
        boolean handled = super.dispatchGenericMotionEvent(mapped);
        mapped.recycle();
        return handled;
    }

    @Override
    public boolean dispatchCapturedPointerEvent(MotionEvent event) {
        MotionEvent mapped = toBuffer(event);
        boolean handled = super.dispatchCapturedPointerEvent(mapped);
        mapped.recycle();
        return handled;
    }
}
