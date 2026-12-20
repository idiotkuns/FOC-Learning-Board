package com.example.focscope;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.os.SystemClock;
import android.util.AttributeSet;
import android.util.TypedValue;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;

import java.util.Locale;

/**
 * 历史/回放示波器：保存较长的采样记录，可左右拖动查看，并选择显示的点数。
 *
 * 与 ScopeView 区别：
 *  - 缓存 60000 点，而不是 2000 点；
 *  - 默认跟随最新数据，手指拖动后进入回放模式；
 *  - 可以切换显示点数（500 / 1000 / 2000 / 5000 / 10000 / 20000 / 50000）。
 */
public final class HistoryScopeView extends View {

    private static final int CAPACITY = 60000;
    public static final int[] DISPLAY_PRESETS = {
            500, 1000, 2000, 5000, 10000, 20000, 50000
    };

    private final float[][] samples = new float[ScopeView.CHANNEL_COUNT][CAPACITY];
    private final long[] times = new long[CAPACITY];
    private int size = 0;
    private long totalSamples = 0L;

    private int[] visibleChannels = {ScopeView.CH_IA, ScopeView.CH_IB, ScopeView.CH_IC,
            ScopeView.CH_ID, ScopeView.CH_IQ, ScopeView.CH_IREF};
    private int displaySamples = 2000;
    private boolean followLive = true;
    private long viewEndAbs = 0L;

    private boolean dragging = false;
    private boolean verticalGesture = false;
    private float downX = 0f;
    private float downY = 0f;
    private long dragStartEndAbs = 0L;
    private int touchSlop = 0;

    private long lastInvalidateMs = 0L;

    private final float density;
    private final float scaledDensity;
    private final Paint gridPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint axisPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint tracePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint emptyPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint badgePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path tracePath = new Path();

    public HistoryScopeView(Context context) {
        this(context, null);
    }

    public HistoryScopeView(Context context, AttributeSet attrs) {
        super(context, attrs);
        density = getResources().getDisplayMetrics().density;
        scaledDensity = TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, 1f,
                getResources().getDisplayMetrics());
        touchSlop = ViewConfiguration.get(context).getScaledTouchSlop();

        gridPaint.setStyle(Paint.Style.STROKE);
        gridPaint.setStrokeWidth(1.0f * density);
        gridPaint.setColor(Color.parseColor("#1C2E45"));

        axisPaint.setStyle(Paint.Style.STROKE);
        axisPaint.setStrokeWidth(1.4f * density);
        axisPaint.setColor(Color.parseColor("#35536F"));

        textPaint.setColor(Color.parseColor("#7E9BB7"));
        textPaint.setTextSize(10f * scaledDensity);

        tracePaint.setStyle(Paint.Style.STROKE);
        tracePaint.setStrokeJoin(Paint.Join.ROUND);
        tracePaint.setStrokeCap(Paint.Cap.ROUND);
        tracePaint.setStrokeWidth(2.0f * density);

        emptyPaint.setColor(Color.parseColor("#526B83"));
        emptyPaint.setTextSize(13f * scaledDensity);
        emptyPaint.setTextAlign(Paint.Align.CENTER);

        badgePaint.setTextSize(11f * scaledDensity);
        badgePaint.setTextAlign(Paint.Align.RIGHT);
        badgePaint.setFakeBoldText(true);
    }

    public void push(float[] values, long timeMs) {
        if (values == null) {
            return;
        }
        int n = Math.min(values.length, ScopeView.CHANNEL_COUNT);
        long abs = totalSamples;
        int slot = (int) (abs % CAPACITY);
        for (int ch = 0; ch < n; ch++) {
            samples[ch][slot] = values[ch];
        }
        times[slot] = timeMs;
        totalSamples++;
        if (size < CAPACITY) {
            size++;
        }
        if (followLive) {
            viewEndAbs = totalSamples;
        }
        long now = SystemClock.uptimeMillis();
        if (now - lastInvalidateMs >= 33L) {
            lastInvalidateMs = now;
            invalidate();
        }
    }

    public void clear() {
        size = 0;
        totalSamples = 0L;
        viewEndAbs = 0L;
        followLive = true;
        invalidate();
    }

    public void setVisibleChannels(int[] channels) {
        if (channels == null) {
            return;
        }
        visibleChannels = channels.clone();
        invalidate();
    }

    public void setDisplaySamples(int count) {
        displaySamples = Math.max(100, Math.min(count, CAPACITY));
        invalidate();
    }

    public int getDisplaySamples() {
        return displaySamples;
    }

    public int cycleDisplaySamples() {
        int next = DISPLAY_PRESETS[0];
        for (int preset : DISPLAY_PRESETS) {
            if (preset > displaySamples) {
                next = preset;
                break;
            }
        }
        setDisplaySamples(next);
        return displaySamples;
    }

    public void setFollowLive(boolean follow) {
        followLive = follow;
        if (follow) {
            viewEndAbs = totalSamples;
        }
        invalidate();
    }

    public boolean isFollowingLive() {
        return followLive;
    }

    private long oldestAbs() {
        return totalSamples - size;
    }

    private long currentWindowEndAbs() {
        long newest = totalSamples;
        if (newest <= 0L || size <= 0) {
            return 0L;
        }
        long oldest = oldestAbs();
        long end = followLive ? newest : viewEndAbs;
        if (end > newest) {
            end = newest;
        }
        if (end < oldest + 1L) {
            end = oldest + 1L;
        }
        return end;
    }

    private float sampleValue(long abs, int channel) {
        return samples[channel][(int) (abs % CAPACITY)];
    }

    private long sampleTime(long abs) {
        return times[(int) (abs % CAPACITY)];
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        int width = getWidth();
        int height = getHeight();
        if (width <= 0 || height <= 0) {
            return;
        }

        float padLeft = 50f * density;
        float padRight = 10f * density;
        float padTop = 10f * density;
        float padBottom = 20f * density;
        float plotLeft = padLeft;
        float plotRight = width - padRight;
        float plotTop = padTop;
        float plotBottom = height - padBottom;
        float plotWidth = Math.max(1f, plotRight - plotLeft);
        float plotHeight = Math.max(1f, plotBottom - plotTop);

        if (size < 2) {
            canvas.drawText("等待遥测数据 ...", width * 0.5f, height * 0.5f, emptyPaint);
            return;
        }

        long newest = totalSamples;
        long oldest = oldestAbs();
        long end = followLive ? newest : viewEndAbs;
        if (end > newest) {
            end = newest;
        }
        if (end < oldest + 1L) {
            end = oldest + 1L;
        }
        long start = Math.max(oldest, end - displaySamples);
        if (end - start < 1L) {
            canvas.drawText("等待遥测数据 ...", width * 0.5f, height * 0.5f, emptyPaint);
            return;
        }

        long startTime = sampleTime(start);
        long endTime = sampleTime(end - 1L);
        long span = endTime - startTime;
        if (span <= 0L) {
            span = 1L;
        }

        float min = Float.MAX_VALUE;
        float max = -Float.MAX_VALUE;
        for (int c : visibleChannels) {
            if (c < 0 || c >= ScopeView.CHANNEL_COUNT) {
                continue;
            }
            for (long i = start; i < end; i++) {
                float v = sampleValue(i, c);
                if (Float.isNaN(v) || Float.isInfinite(v)) {
                    continue;
                }
                if (v < min) {
                    min = v;
                }
                if (v > max) {
                    max = v;
                }
            }
        }
        if (min > max) {
            min = -1f;
            max = 1f;
        }
        if (max - min < 1e-4f) {
            float center = (max + min) * 0.5f;
            float half = Math.max(0.5f, Math.abs(center) * 0.1f);
            min = center - half;
            max = center + half;
        } else {
            float margin = (max - min) * 0.10f;
            min -= margin;
            max += margin;
        }

        for (int i = 0; i <= 5; i++) {
            float y = plotTop + plotHeight * i / 5f;
            canvas.drawLine(plotLeft, y, plotRight, y, gridPaint);
        }
        for (int i = 0; i <= 6; i++) {
            float x = plotLeft + plotWidth * i / 6f;
            canvas.drawLine(x, plotTop, x, plotBottom, gridPaint);
        }

        if (min < 0f && max > 0f) {
            float zeroY = plotBottom - (0f - min) / (max - min) * plotHeight;
            canvas.drawLine(plotLeft, zeroY, plotRight, zeroY, axisPaint);
        }

        textPaint.setTextAlign(Paint.Align.LEFT);
        canvas.drawText(formatValue(max), 3f * density, plotTop + 10f * scaledDensity, textPaint);
        canvas.drawText(formatValue((max + min) * 0.5f), 3f * density,
                plotTop + plotHeight * 0.5f + 4f * scaledDensity, textPaint);
        canvas.drawText(formatValue(min), 3f * density, plotBottom, textPaint);

        long count = end - start;
        long step = 1L;
        if (count > (long) (plotWidth * 2f)) {
            step = Math.max(1L, count / (long) (plotWidth * 2f));
        }

        for (int c : visibleChannels) {
            if (c < 0 || c >= ScopeView.CHANNEL_COUNT) {
                continue;
            }
            tracePaint.setColor(ScopeView.COLORS[c]);
            tracePath.reset();
            boolean started = false;
            for (long i = start; i < end; i += step) {
                float v = sampleValue(i, c);
                if (Float.isNaN(v) || Float.isInfinite(v)) {
                    started = false;
                    continue;
                }
                float x = plotLeft + (sampleTime(i) - startTime) / (float) span * plotWidth;
                float y = plotBottom - (v - min) / (max - min) * plotHeight;
                if (x < plotLeft || x > plotRight) {
                    continue;
                }
                if (!started) {
                    tracePath.moveTo(x, y);
                    started = true;
                } else {
                    tracePath.lineTo(x, y);
                }
            }
            if (started) {
                canvas.drawPath(tracePath, tracePaint);
            }
        }

        long latestTime = sampleTime(newest - 1L);
        textPaint.setTextAlign(Paint.Align.LEFT);
        canvas.drawText(timeLabel(sampleTime(start), latestTime),
                plotLeft, height - 5f * density, textPaint);
        textPaint.setTextAlign(Paint.Align.RIGHT);
        canvas.drawText(timeLabel(sampleTime(end - 1L), latestTime),
                plotRight, height - 5f * density, textPaint);

        badgePaint.setColor(followLive ? Color.parseColor("#CC69F0AE")
                : Color.parseColor("#CCFFD740"));
        canvas.drawText(followLive ? "跟随实时" : "回放",
                width - 14f * density, 18f * density, badgePaint);
    }

    private String timeLabel(long t, long latest) {
        long delta = latest - t;
        if (delta <= 50L) {
            return "0s";
        }
        return String.format(Locale.US, "-%.1fs", delta / 1000.0f);
    }

    private String formatValue(float value) {
        float abs = Math.abs(value);
        if (abs >= 1000f) {
            return String.format(Locale.US, "%.0f", value);
        }
        if (abs >= 100f) {
            return String.format(Locale.US, "%.1f", value);
        }
        if (abs >= 10f) {
            return String.format(Locale.US, "%.2f", value);
        }
        return String.format(Locale.US, "%.3f", value);
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (size < 2) {
            return super.onTouchEvent(event);
        }
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                downX = event.getX();
                downY = event.getY();
                dragStartEndAbs = currentWindowEndAbs();
                dragging = false;
                verticalGesture = false;
                return true;

            case MotionEvent.ACTION_MOVE:
                float dx = event.getX() - downX;
                float dy = event.getY() - downY;
                if (!dragging && !verticalGesture) {
                    if (Math.abs(dx) > touchSlop && Math.abs(dx) > Math.abs(dy)) {
                        dragging = true;
                        if (getParent() != null) {
                            getParent().requestDisallowInterceptTouchEvent(true);
                        }
                    } else if (Math.abs(dy) > touchSlop && Math.abs(dy) >= Math.abs(dx)) {
                        verticalGesture = true;
                        if (getParent() != null) {
                            getParent().requestDisallowInterceptTouchEvent(false);
                        }
                        return false;
                    }
                }
                if (!dragging) {
                    return true;
                }
                float plotWidth = Math.max(1f, getWidth() - 60f * density);
                long deltaSamples = (long) ((dx / plotWidth) * displaySamples);
                long newest = totalSamples;
                long oldest = oldestAbs();
                long end = dragStartEndAbs - deltaSamples;
                long minEnd = Math.min(newest, oldest + 1L);
                if (end < minEnd) {
                    end = minEnd;
                }
                if (end > newest) {
                    end = newest;
                }
                viewEndAbs = end;
                followLive = end >= newest;
                invalidate();
                return true;

            case MotionEvent.ACTION_UP:
                if (!dragging) {
                    performClick();
                }
                dragging = false;
                verticalGesture = false;
                if (getParent() != null) {
                    getParent().requestDisallowInterceptTouchEvent(false);
                }
                return true;

            case MotionEvent.ACTION_CANCEL:
                dragging = false;
                verticalGesture = false;
                if (getParent() != null) {
                    getParent().requestDisallowInterceptTouchEvent(false);
                }
                return true;

            default:
                return true;
        }
    }

    @Override
    public boolean performClick() {
        return super.performClick();
    }
}
