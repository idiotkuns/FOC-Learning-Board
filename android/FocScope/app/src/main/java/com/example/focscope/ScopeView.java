package com.example.focscope;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.os.SystemClock;
import android.util.AttributeSet;
import android.util.TypedValue;
import android.view.View;

import java.util.Locale;

/** 多通道示波器视图，数据由 BLE/SPP 遥测帧持续推入。 */
public final class ScopeView extends View {

    public static final int CH_IA = 0;
    public static final int CH_IB = 1;
    public static final int CH_IC = 2;
    public static final int CH_ID = 3;
    public static final int CH_IQ = 4;
    public static final int CH_IREF = 5;
    public static final int CH_VD = 6;
    public static final int CH_VQ = 7;
    public static final int CH_SPEED = 8;
    public static final int CH_MECH = 9;
    public static final int CH_ELEC = 10;
    public static final int CH_DUTY_A = 11;
    public static final int CH_DUTY_B = 12;
    public static final int CH_DUTY_C = 13;
    public static final int CH_TORQUE = 14;
    public static final int CHANNEL_COUNT = 15;

    public static final String[] LABELS = {
            "IA", "IB", "IC", "ID", "IQ", "IREF", "VD", "VQ",
            "转速", "机械角", "电角度", "PWM A", "PWM B", "PWM C", "力矩≈"
    };

    public static final String[] UNITS = {
            "A", "A", "A", "A", "A", "A", "V", "V",
            "rpm", "°", "°", "%", "%", "%", "N·m"
    };

    public static final int[] COLORS = {
            Color.parseColor("#00E5FF"),
            Color.parseColor("#448AFF"),
            Color.parseColor("#FF4081"),
            Color.parseColor("#69F0AE"),
            Color.parseColor("#FFD740"),
            Color.parseColor("#FFFFFF"),
            Color.parseColor("#FF8A65"),
            Color.parseColor("#B388FF"),
            Color.parseColor("#00E676"),
            Color.parseColor("#FFAB00"),
            Color.parseColor("#40C4FF"),
            Color.parseColor("#00E5FF"),
            Color.parseColor("#448AFF"),
            Color.parseColor("#FF4081"),
            Color.parseColor("#EEFF41")
    };

    private static final int CAPACITY = 2000;

    private final float[][] samples = new float[CHANNEL_COUNT][CAPACITY];
    private final long[] times = new long[CAPACITY];
    private int head = 0;
    private int size = 0;

    private int[] visibleChannels = {CH_IA, CH_IB, CH_IC, CH_ID, CH_IQ, CH_IREF};
    private long windowMs = 5000L;
    private boolean paused = false;
    private long lastInvalidateMs = 0L;

    private final float density;
    private final float scaledDensity;
    private final Paint gridPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint axisPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint tracePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint emptyPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path tracePath = new Path();

    public ScopeView(Context context) {
        this(context, null);
    }

    public ScopeView(Context context, AttributeSet attrs) {
        super(context, attrs);
        density = getResources().getDisplayMetrics().density;
        scaledDensity = TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, 1f,
                getResources().getDisplayMetrics());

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
        tracePaint.setStrokeWidth(2.2f * density);

        emptyPaint.setColor(Color.parseColor("#526B83"));
        emptyPaint.setTextSize(13f * scaledDensity);
        emptyPaint.setTextAlign(Paint.Align.CENTER);
    }

    public void push(float[] values, long timeMs) {
        if (values == null) {
            return;
        }
        int n = Math.min(values.length, CHANNEL_COUNT);
        for (int ch = 0; ch < n; ch++) {
            samples[ch][head] = values[ch];
        }
        times[head] = timeMs;
        head = (head + 1) % CAPACITY;
        if (size < CAPACITY) {
            size++;
        }
        long now = SystemClock.uptimeMillis();
        if (!paused && now - lastInvalidateMs >= 33L) {
            lastInvalidateMs = now;
            invalidate();
        }
    }

    public void clear() {
        head = 0;
        size = 0;
        invalidate();
    }

    public void setPaused(boolean value) {
        paused = value;
        if (!value) {
            invalidate();
        }
    }

    public boolean isPaused() {
        return paused;
    }

    public void setWindowMs(long ms) {
        windowMs = Math.max(1000L, ms);
        invalidate();
    }

    public long getWindowMs() {
        return windowMs;
    }

    public void setVisibleChannels(int[] channels) {
        if (channels == null) {
            return;
        }
        visibleChannels = channels.clone();
        invalidate();
    }

    private int physicalIndex(int logicalIndex) {
        int oldest = (head - size + CAPACITY) % CAPACITY;
        return (oldest + logicalIndex) % CAPACITY;
    }

    private long sampleTime(int logicalIndex) {
        return times[physicalIndex(logicalIndex)];
    }

    private float sampleValue(int logicalIndex, int channel) {
        return samples[channel][physicalIndex(logicalIndex)];
    }

    private int firstSampleAtOrAfter(long t) {
        int low = 0;
        int high = size - 1;
        int answer = size - 1;
        while (low <= high) {
            int mid = (low + high) >>> 1;
            if (sampleTime(mid) >= t) {
                answer = mid;
                high = mid - 1;
            } else {
                low = mid + 1;
            }
        }
        return Math.max(0, answer - 1);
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
            if (paused) {
                drawPausedBadge(canvas, width, height);
            }
            return;
        }

        long endTime = sampleTime(size - 1);
        long startTime = endTime - windowMs;
        int first = firstSampleAtOrAfter(startTime);
        long span = endTime - startTime;
        if (span <= 0) {
            span = 1;
        }

        float min = Float.MAX_VALUE;
        float max = -Float.MAX_VALUE;
        for (int c : visibleChannels) {
            if (c < 0 || c >= CHANNEL_COUNT) {
                continue;
            }
            for (int i = first; i < size; i++) {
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

        // 网格
        for (int i = 0; i <= 5; i++) {
            float y = plotTop + plotHeight * i / 5f;
            canvas.drawLine(plotLeft, y, plotRight, y, gridPaint);
        }
        for (int i = 0; i <= 6; i++) {
            float x = plotLeft + plotWidth * i / 6f;
            canvas.drawLine(x, plotTop, x, plotBottom, gridPaint);
        }

        // 零线
        if (min < 0f && max > 0f) {
            float zeroY = plotBottom - (0f - min) / (max - min) * plotHeight;
            canvas.drawLine(plotLeft, zeroY, plotRight, zeroY, axisPaint);
        }

        // Y 轴刻度
        textPaint.setTextAlign(Paint.Align.LEFT);
        canvas.drawText(formatValue(max), 3f * density, plotTop + 10f * scaledDensity, textPaint);
        canvas.drawText(formatValue((max + min) * 0.5f), 3f * density,
                plotTop + plotHeight * 0.5f + 4f * scaledDensity, textPaint);
        canvas.drawText(formatValue(min), 3f * density, plotBottom, textPaint);

        // 曲线
        for (int c : visibleChannels) {
            if (c < 0 || c >= CHANNEL_COUNT) {
                continue;
            }
            tracePaint.setColor(COLORS[c]);
            tracePath.reset();
            boolean started = false;
            for (int i = first; i < size; i++) {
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

        // 时间轴
        textPaint.setTextAlign(Paint.Align.LEFT);
        canvas.drawText(String.format(Locale.US, "-%.1f s", windowMs / 1000.0f),
                plotLeft, height - 5f * density, textPaint);
        textPaint.setTextAlign(Paint.Align.RIGHT);
        canvas.drawText("现在", plotRight, height - 5f * density, textPaint);

        if (paused) {
            drawPausedBadge(canvas, width, height);
        }
    }

    private void drawPausedBadge(Canvas canvas, int width, int height) {
        Paint badge = new Paint(Paint.ANTI_ALIAS_FLAG);
        badge.setColor(Color.parseColor("#CCFFD740"));
        badge.setTextSize(11f * scaledDensity);
        badge.setTextAlign(Paint.Align.RIGHT);
        badge.setFakeBoldText(true);
        canvas.drawText("已暂停", width - 14f * density, 18f * density, badge);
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
}
