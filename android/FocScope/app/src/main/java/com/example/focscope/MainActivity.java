package com.example.focscope;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothManager;
import android.content.Context;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.text.InputType;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.TextUtils;
import android.text.style.ForegroundColorSpan;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * FOC 蓝牙示波器和参数上位机。
 *
 * 编译目标 API 34，最低 API 23，纯 Android 平台 Java API，不依赖 AndroidX。
 */
public class MainActivity extends Activity {

    private static final int REQ_BT_CONNECT = 101;

    private static final int COLOR_BG = Color.parseColor("#050A12");
    private static final int COLOR_CARD = Color.parseColor("#0C1624");
    private static final int COLOR_CARD2 = Color.parseColor("#101E2E");
    private static final int COLOR_STROKE = Color.parseColor("#1B3045");
    private static final int COLOR_TEXT = Color.parseColor("#E8F4FF");
    private static final int COLOR_MUTED = Color.parseColor("#8299B0");
    private static final int COLOR_CYAN = Color.parseColor("#00E5FF");
    private static final int COLOR_GREEN = Color.parseColor("#69F0AE");
    private static final int COLOR_RED = Color.parseColor("#FF5C7A");
    private static final int COLOR_AMBER = Color.parseColor("#FFD740");

    private static final String[] CHANNEL_TAB_LABELS = {
            "电流", "dq", "速度", "角度", "电压", "PWM", "力矩"
    };

    private static final int[][] CHANNEL_GROUPS = {
            {ScopeView.CH_IA, ScopeView.CH_IB, ScopeView.CH_IC,
                    ScopeView.CH_ID, ScopeView.CH_IQ, ScopeView.CH_IREF},
            {ScopeView.CH_ID, ScopeView.CH_IQ, ScopeView.CH_IREF},
            {ScopeView.CH_SPEED},
            {ScopeView.CH_MECH, ScopeView.CH_ELEC},
            {ScopeView.CH_VD, ScopeView.CH_VQ},
            {ScopeView.CH_DUTY_A, ScopeView.CH_DUTY_B, ScopeView.CH_DUTY_C},
            {ScopeView.CH_TORQUE}
    };

    private BluetoothAdapter adapter;
    private BluetoothSppService bt;
    private BluetoothSppService.Listener btListener;
    private boolean connected = false;
    private boolean connecting = false;
    private boolean disconnecting = false;
    private boolean destroyed = false;
    private String connectedName = "";
    private Runnable pendingPermissionAction;
    private int currentDir = 1;
    private int streamRate = 100;
    private int selectedMainTab = 0;
    private int selectedChannelTab = 0;
    private int selectedHistoryChannelTab = 0;
    private float kt = 0.05f;
    private long lastMetricUpdateMs = 0L;

    private final Handler uiHandler = new Handler(Looper.getMainLooper());
    private final ArrayDeque<String> logLines = new ArrayDeque<>();

    private TextView tvConn;
    private Button btnConnect;
    private Button[] mainTabs;
    private View[] mainContents;
    private Button[] channelTabs;
    private ScopeView scopeView;
    private HistoryScopeView historyScopeView;
    private Button[] historyChannelTabs;
    private TextView tvHistoryLegend;
    private TextView tvLegend;
    private TextView tvDrive;
    private TextView[] metricValues;
    private Button btnPause;
    private Button btnClear;
    private Button btnWindow;
    private Button btnHistorySamples;
    private Button btnHistoryFollow;
    private TextView tvLog;
    private Button btnDirToggle;

    private EditText etOpenHz;
    private EditText etOpenA;
    private EditText etTorque;
    private EditText etSpeed;
    private EditText etPos;

    private EditText etPp;
    private EditText etLimit;
    private EditText etVbus;
    private EditText etOffset;
    private EditText etDir;
    private EditText etStream;
    private EditText etVofa;
    private EditText etKt;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(buildRoot());
        setupBluetooth();
        selectMainTab(0);
        selectChannelTab(0);
        selectHistoryChannelTab(0);
        updateConnectionUi();
        updateDirButton();
    }

    @Override
    protected void onDestroy() {
        destroyed = true;
        if (bt != null) {
            if (connected) {
                // 关闭界面时让电机停下来，避免蓝牙断开后电机继续转动。
                bt.disconnectGracefully();
            } else {
                // 取消仍在进行的连接尝试。
                bt.disconnect();
            }
        }
        uiHandler.removeCallbacksAndMessages(null);
        super.onDestroy();
    }

    private View buildRoot() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(COLOR_BG);

        root.addView(buildHeader(), new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        LinearLayout tabRow = new LinearLayout(this);
        tabRow.setOrientation(LinearLayout.HORIZONTAL);
        tabRow.setPadding(dp(10), dp(2), dp(10), dp(8));
        mainTabs = new Button[4];
        String[] labels = {"示波器", "回放", "控制", "设置"};
        for (int i = 0; i < labels.length; i++) {
            final int index = i;
            Button b = button(labels[i], COLOR_CARD, COLOR_STROKE, COLOR_MUTED, 12f,
                    v -> selectMainTab(index));
            mainTabs[i] = b;
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            lp.setMargins(dp(3), 0, dp(3), 0);
            tabRow.addView(b, lp);
        }
        root.addView(tabRow, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        FrameLayout container = new FrameLayout(this);
        LinearLayout.LayoutParams containerLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        root.addView(container, containerLp);

        mainContents = new View[4];
        mainContents[0] = buildScopeContent();
        mainContents[1] = buildHistoryContent();
        mainContents[2] = buildControlContent();
        mainContents[3] = buildSetupContent();
        for (View content : mainContents) {
            container.addView(content, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }
        return root;
    }

    private View buildHeader() {
        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.VERTICAL);
        header.setPadding(dp(14), dp(10), dp(14), dp(6));

        LinearLayout titleRow = new LinearLayout(this);
        titleRow.setOrientation(LinearLayout.HORIZONTAL);
        titleRow.setGravity(Gravity.CENTER_VERTICAL);

        LinearLayout titleColumn = new LinearLayout(this);
        titleColumn.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams titleColumnLp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        titleRow.addView(titleColumn, titleColumnLp);

        TextView title = text("FOC SCOPE", 22f, COLOR_TEXT, true);
        title.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        titleColumn.addView(title);
        TextView subtitle = text("STM32F407 · MT6701 · JDY-31 SPP", 9.5f, COLOR_MUTED, false);
        titleColumn.addView(subtitle);

        btnConnect = button("连接 JDY-31", COLOR_CARD, COLOR_CYAN, COLOR_CYAN, 12f,
                v -> onConnectClicked());
        btnConnect.setMinWidth(dp(104));
        LinearLayout.LayoutParams connectLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        connectLp.setMargins(dp(8), 0, 0, 0);
        titleRow.addView(btnConnect, connectLp);
        header.addView(titleRow);

        tvConn = text("未连接 · 请先在系统蓝牙中配对 JDY-31", 10.5f, COLOR_MUTED, false);
        tvConn.setSingleLine(true);
        tvConn.setEllipsize(TextUtils.TruncateAt.END);
        LinearLayout.LayoutParams connLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        connLp.setMargins(0, dp(7), 0, 0);
        header.addView(tvConn, connLp);

        View divider = new View(this);
        divider.setBackgroundColor(COLOR_STROKE);
        header.addView(divider, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(1)));

        return header;
    }

    private View buildScopeContent() {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);

        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(10), dp(8), dp(10), dp(24));
        scroll.addView(content, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        metricValues = new TextView[12];

        LinearLayout row1 = metricRow();
        metricValues[0] = addMetricTile(row1, "转速 rpm");
        metricValues[1] = addMetricTile(row1, "位置 °");
        metricValues[2] = addMetricTile(row1, "力矩≈ N·m");
        metricValues[3] = addMetricTile(row1, "Iq A");
        content.addView(row1, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        LinearLayout row2 = metricRow();
        metricValues[4] = addMetricTile(row2, "Id A");
        metricValues[5] = addMetricTile(row2, "母线 V");
        metricValues[6] = addMetricTile(row2, "电角度 °");
        metricValues[7] = addMetricTile(row2, "模式");
        LinearLayout.LayoutParams row2Lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        row2Lp.setMargins(0, dp(2), 0, 0);
        content.addView(row2, row2Lp);

        LinearLayout row3 = metricRow();
        metricValues[8] = addMetricTile(row3, "目标");
        metricValues[9] = addMetricTile(row3, "方向");
        metricValues[10] = addMetricTile(row3, "极对数");
        metricValues[11] = addMetricTile(row3, "电流上限 A");
        LinearLayout.LayoutParams row3Lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        row3Lp.setMargins(0, dp(2), 0, 0);
        content.addView(row3, row3Lp);

        tvDrive = text("状态：等待数据", 10.5f, COLOR_MUTED, false);
        tvDrive.setSingleLine(true);
        tvDrive.setEllipsize(TextUtils.TruncateAt.END);
        LinearLayout.LayoutParams driveLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        driveLp.setMargins(dp(3), dp(6), dp(3), dp(2));
        content.addView(tvDrive, driveLp);

        LinearLayout waveHeader = new LinearLayout(this);
        waveHeader.setOrientation(LinearLayout.HORIZONTAL);
        waveHeader.setGravity(Gravity.CENTER_VERTICAL);
        TextView waveTitle = text("实时波形", 13f, COLOR_CYAN, true);
        waveHeader.addView(waveTitle, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        btnPause = smallButton("暂停", v -> {
            if (scopeView == null) {
                return;
            }
            scopeView.setPaused(!scopeView.isPaused());
            btnPause.setText(scopeView.isPaused() ? "继续" : "暂停");
        });
        btnClear = smallButton("清空", v -> {
            if (scopeView != null) {
                scopeView.clear();
            }
        });
        btnWindow = smallButton("5s", v -> {
            if (scopeView == null) {
                return;
            }
            long next = scopeView.getWindowMs() == 5000L ? 10000L : 5000L;
            scopeView.setWindowMs(next);
            btnWindow.setText(next == 5000L ? "5s" : "10s");
        });
        waveHeader.addView(btnPause, wrapLp(2));
        waveHeader.addView(btnClear, wrapLp(2));
        waveHeader.addView(btnWindow, wrapLp(2));

        LinearLayout.LayoutParams waveHeaderLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        waveHeaderLp.setMargins(0, dp(8), 0, dp(2));
        content.addView(waveHeader, waveHeaderLp);

        HorizontalScrollView channelScroll = new HorizontalScrollView(this);
        channelScroll.setHorizontalScrollBarEnabled(false);
        LinearLayout channelRow = new LinearLayout(this);
        channelRow.setOrientation(LinearLayout.HORIZONTAL);
        channelTabs = new Button[CHANNEL_TAB_LABELS.length];
        for (int i = 0; i < CHANNEL_TAB_LABELS.length; i++) {
            final int index = i;
            Button b = button(CHANNEL_TAB_LABELS[i], COLOR_CARD2, COLOR_STROKE,
                    COLOR_MUTED, 10.5f, v -> selectChannelTab(index));
            channelTabs[i] = b;
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.setMargins(dp(2), dp(2), dp(2), dp(2));
            channelRow.addView(b, lp);
        }
        channelScroll.addView(channelRow, new HorizontalScrollView.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        content.addView(channelScroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        scopeView = new ScopeView(this);
        scopeView.setBackground(rounded(COLOR_CARD, COLOR_STROKE, 12f));
        scopeView.setClipToOutline(true);
        LinearLayout.LayoutParams scopeLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(296));
        scopeLp.setMargins(0, dp(4), 0, 0);
        content.addView(scopeView, scopeLp);

        tvLegend = text("", 10f, COLOR_MUTED, false);
        tvLegend.setSingleLine(true);
        tvLegend.setEllipsize(TextUtils.TruncateAt.END);
        LinearLayout.LayoutParams legendLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        legendLp.setMargins(dp(4), dp(5), dp(4), dp(2));
        content.addView(tvLegend, legendLp);

        TextView footer = text("47 字节 V2 遥测帧 · 缓存 2000 点", 9f, COLOR_MUTED, false);
        footer.setPadding(0, dp(4), 0, 0);
        content.addView(footer);

        return scroll;
    }

    private View buildHistoryContent() {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);

        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(10), dp(8), dp(10), dp(24));
        scroll.addView(content, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView note = text("历史回放：手指左右拖动波形查看更早的数据；点“点数”切换显示窗口大小。", 10.5f,
                COLOR_MUTED, false);
        content.addView(note, matchWrapLp(0, 0, 0, 6));

        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        TextView title = text("历史波形", 13f, COLOR_CYAN, true);
        header.addView(title, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        btnHistorySamples = smallButton("点数 2000", v -> {
            if (historyScopeView == null) {
                return;
            }
            int count = historyScopeView.cycleDisplaySamples();
            btnHistorySamples.setText("点数 " + count);
        });
        btnHistoryFollow = smallButton("回到最新", v -> {
            if (historyScopeView != null) {
                historyScopeView.setFollowLive(true);
            }
        });
        header.addView(btnHistorySamples, wrapLp(2));
        header.addView(btnHistoryFollow, wrapLp(2));
        content.addView(header, matchWrapLp(0, 0, 0, 2));

        HorizontalScrollView channelScroll = new HorizontalScrollView(this);
        channelScroll.setHorizontalScrollBarEnabled(false);
        LinearLayout channelRow = new LinearLayout(this);
        channelRow.setOrientation(LinearLayout.HORIZONTAL);
        historyChannelTabs = new Button[CHANNEL_TAB_LABELS.length];
        for (int i = 0; i < CHANNEL_TAB_LABELS.length; i++) {
            final int index = i;
            Button b = button(CHANNEL_TAB_LABELS[i], COLOR_CARD2, COLOR_STROKE,
                    COLOR_MUTED, 10.5f, v -> selectHistoryChannelTab(index));
            historyChannelTabs[i] = b;
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.setMargins(dp(2), dp(2), dp(2), dp(2));
            channelRow.addView(b, lp);
        }
        channelScroll.addView(channelRow, new HorizontalScrollView.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        content.addView(channelScroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        historyScopeView = new HistoryScopeView(this);
        historyScopeView.setBackground(rounded(COLOR_CARD, COLOR_STROKE, 12f));
        historyScopeView.setClipToOutline(true);
        LinearLayout.LayoutParams scopeLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(296));
        scopeLp.setMargins(0, dp(4), 0, 0);
        content.addView(historyScopeView, scopeLp);

        tvHistoryLegend = text("", 10f, COLOR_MUTED, false);
        tvHistoryLegend.setSingleLine(true);
        tvHistoryLegend.setEllipsize(TextUtils.TruncateAt.END);
        LinearLayout.LayoutParams legendLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        legendLp.setMargins(dp(4), dp(5), dp(4), dp(2));
        content.addView(tvHistoryLegend, legendLp);

        TextView footer = text("缓存 60000 点 · 可左右拖动 · 点数选择显示窗口", 9f, COLOR_MUTED, false);
        footer.setPadding(0, dp(4), 0, 0);
        content.addView(footer);

        return scroll;
    }

    private View buildControlContent() {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(10), dp(8), dp(10), dp(24));
        scroll.addView(content, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView safety = text(
                "首次使用：STOP → CAL → ALIGN。运行前确认电机已固定、转轴可自由转动；"
                        + "CAL/ALIGN 期间电机会动作。断开连接会自动 FOC STOP。"
                        + "OPEN/TORQUE/SPEED/POS 运行中再次点击“启动/更新”可实时修改目标；"
                        + "极对数、方向、母线电压和角度偏移需先 STOP。",
                10.5f, COLOR_AMBER, false);
        safety.setBackground(rounded(COLOR_CARD, COLOR_STROKE, 10f));
        safety.setPadding(dp(10), dp(8), dp(10), dp(8));
        safety.setLineSpacing(0, 1.15f);
        content.addView(safety, matchWrapLp(0, 8, 0, 0));

        content.addView(sectionTitle("运行模式（运行中可直接更新目标）"), matchWrapLp(0, 4, 0, 2));

        LinearLayout modeRow = new LinearLayout(this);
        modeRow.setOrientation(LinearLayout.HORIZONTAL);
        Button stop = button("STOP", Color.parseColor("#3A1622"), COLOR_RED, COLOR_RED,
                13f, v -> sendCommand("FOC STOP"));
        stop.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        Button cal = smallButton("校准 CAL", v -> sendCommand("FOC CAL"));
        Button align = smallButton("对齐 ALIGN", v -> sendCommand("FOC ALIGN"));
        modeRow.addView(stop, wrapWeightLp(1.25f, 2));
        modeRow.addView(cal, wrapWeightLp(1f, 2));
        modeRow.addView(align, wrapWeightLp(1f, 2));
        content.addView(modeRow, matchWrapLp(0, 2, 0, 2));

        btnDirToggle = smallButton("方向 +1", v -> confirmDirectionChange());
        LinearLayout dirRow = new LinearLayout(this);
        dirRow.setOrientation(LinearLayout.HORIZONTAL);
        dirRow.addView(btnDirToggle, wrapWeightLp(1f, 2));
        Button status = smallButton("读取状态", v -> sendCommand("FOC STATUS"));
        dirRow.addView(status, wrapWeightLp(1f, 2));
        content.addView(dirRow, matchWrapLp(0, 0, 0, 5));

        etOpenHz = newField("频率 Hz", "5");
        etOpenA = newField("电流 A", "0.3");
        LinearLayout openCard = modeCard("开环 OPEN", "强制角电流控制：输入电频率和电流幅值。");
        Button openBtn = smallButton("启动/更新", v -> startOpenLoop());
        openCard.addView(fieldRow(new EditText[]{etOpenHz, etOpenA}, openBtn), matchWrapLp(0, 5, 0, 0));
        content.addView(openCard, matchWrapLp(0, 3, 0, 0));

        etTorque = newField("Iq 电流 A", "0.5");
        LinearLayout torqueCard = modeCard("力矩 TORQUE", "编码器闭环，Id=0，直接给定 Iq 电流。");
        addSingleFieldMode(torqueCard, etTorque, "启动/更新", v -> startTorque());
        content.addView(torqueCard, matchWrapLp(0, 3, 0, 0));

        etSpeed = newField("转速 rpm", "60");
        LinearLayout speedCard = modeCard("速度 SPEED", "外环速度 PI → Iq 电流环。");
        addSingleFieldMode(speedCard, etSpeed, "启动/更新", v -> startSpeed());
        content.addView(speedCard, matchWrapLp(0, 3, 0, 0));

        etPos = newField("目标角度 °", "0");
        LinearLayout posCard = modeCard("位置 POS", "外环位置 P → 速度环 → 电流环，最短路径。");
        addSingleFieldMode(posCard, etPos, "启动/更新", v -> startPosition());
        content.addView(posCard, matchWrapLp(0, 3, 0, 0));

        content.addView(sectionTitle("通信日志"), matchWrapLp(0, 8, 0, 3));
        tvLog = text("等待连接...", 9.5f, COLOR_MUTED, false);
        tvLog.setTypeface(Typeface.MONOSPACE);
        tvLog.setBackground(rounded(Color.parseColor("#07111C"), COLOR_STROKE, 9f));
        tvLog.setPadding(dp(9), dp(7), dp(9), dp(7));
        tvLog.setMinHeight(dp(74));
        tvLog.setTextIsSelectable(true);
        content.addView(tvLog, matchWrapLp(0, 0, 0, 0));

        return scroll;
    }

    private View buildSetupContent() {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(10), dp(8), dp(10), dp(24));
        scroll.addView(content, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView note = text(
                "极对数和方向修改会让固件停止电机并使编码器对齐失效；修改后请重新 FOC ALIGN。"
                        + "极对数、方向、母线电压和角度偏移需先 STOP。"
                        + "OPEN/TORQUE/SPEED/POS 运行中可直接更新目标。"
                        + "Kt 只用于 App 估算力矩，固件不提供转矩常数。",
                10.5f, COLOR_AMBER, false);
        note.setBackground(rounded(COLOR_CARD, COLOR_STROKE, 10f));
        note.setPadding(dp(10), dp(8), dp(10), dp(8));
        note.setLineSpacing(0, 1.15f);
        content.addView(note, matchWrapLp(0, 0, 0, 8));

        content.addView(sectionTitle("电机与硬件参数"), matchWrapLp(0, 3, 0, 3));

        LinearLayout params = new LinearLayout(this);
        params.setOrientation(LinearLayout.VERTICAL);
        params.setBackground(rounded(COLOR_CARD, COLOR_STROKE, 10f));
        params.setPadding(dp(9), dp(8), dp(9), dp(8));

        etPp = newField("1~32", "7");
        etLimit = newField("0~3 A", "2.0");
        etVbus = newField("6~30 V", "12");
        etOffset = newField("电角度偏移 °", "0");
        etDir = newField("1 或 -1", "1");
        etStream = newField("0~200 Hz", "100");
        etVofa = newField("0~1000 Hz", "1000");
        etKt = newField("N·m/A", "0.05");

        addSettingRow(params, "极对数", etPp, "设定", v -> setPolePairs());
        addSettingRow(params, "电流上限", etLimit, "设定", v -> setCurrentLimit());
        addSettingRow(params, "母线电压", etVbus, "设定", v -> setVbus());
        addSettingRow(params, "角度偏移", etOffset, "设定", v -> setOffset());
        addSettingRow(params, "方向", etDir, "设定", v -> setDirection());
        addSettingRow(params, "遥测频率", etStream, "应用", v -> setStreamRate());
        addSettingRow(params, "VOFA 输出", etVofa, "应用", v -> setVofaRate());
        addSettingRow(params, "Kt 力矩常数", etKt, "应用", v -> applyKt());

        content.addView(params, matchWrapLp(0, 0, 0, 6));

        content.addView(sectionTitle("板载 LED"), matchWrapLp(0, 4, 0, 3));
        LinearLayout ledRow = new LinearLayout(this);
        ledRow.setOrientation(LinearLayout.HORIZONTAL);
        Button led1On = smallButton("LED1 开", v -> sendCommand("LED1 ON"));
        Button led1Off = smallButton("LED1 关", v -> sendCommand("LED1 OFF"));
        Button led2On = smallButton("LED2 开", v -> sendCommand("LED2 ON"));
        Button led2Off = smallButton("LED2 关", v -> sendCommand("LED2 OFF"));
        ledRow.addView(led1On, wrapWeightLp(1f, 2));
        ledRow.addView(led1Off, wrapWeightLp(1f, 2));
        ledRow.addView(led2On, wrapWeightLp(1f, 2));
        ledRow.addView(led2Off, wrapWeightLp(1f, 2));
        content.addView(ledRow, matchWrapLp(0, 0, 0, 6));

        LinearLayout actionRow = new LinearLayout(this);
        actionRow.setOrientation(LinearLayout.HORIZONTAL);
        Button help = smallButton("帮助 HELP", v -> sendCommand("FOC HELP"));
        Button read = smallButton("状态 STATUS", v -> sendCommand("FOC STATUS"));
        actionRow.addView(help, wrapWeightLp(1f, 2));
        actionRow.addView(read, wrapWeightLp(1f, 2));
        content.addView(actionRow, matchWrapLp(0, 0, 0, 6));

        content.addView(sectionTitle("连接说明"), matchWrapLp(0, 4, 0, 3));
        TextView info = text(
                "1. 手机先与 JDY-31 在系统蓝牙中配对。\n"
                        + "2. 点击顶部“连接 JDY-31”，选择已配对设备。\n"
                        + "3. 连接后 App 自动发送 FOC STREAM 100 和 FOC STATUS。\n"
                        + "4. JDY-31 波特率需与固件一致（115200, 8N1）。\n"
                        + "5. 断开连接会先 FOC STOP 再关闭遥测，避免电机失控。\n"
                        + "6. USART1 (PA9/PA10, 2 Mbps) 连续输出 VOFA+ JustFloat，"
                        + "可在“VOFA 输出”里修改频率；需要外接 USB-TTL。",
                10.5f, COLOR_MUTED, false);
        info.setBackground(rounded(COLOR_CARD, COLOR_STROKE, 10f));
        info.setPadding(dp(10), dp(8), dp(10), dp(8));
        info.setLineSpacing(0, 1.18f);
        content.addView(info, matchWrapLp(0, 0, 0, 0));

        return scroll;
    }

    private void addSingleFieldMode(LinearLayout card, EditText field, String buttonText,
                                    View.OnClickListener listener) {
        Button b = smallButton(buttonText, listener);
        card.addView(fieldRow(new EditText[]{field}, b), matchWrapLp(0, 5, 0, 0));
    }

    private LinearLayout modeCard(String title, String description) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(rounded(COLOR_CARD, COLOR_STROKE, 10f));
        card.setPadding(dp(9), dp(8), dp(9), dp(9));
        TextView t = text(title, 11.5f, COLOR_TEXT, true);
        card.addView(t);
        TextView d = text(description, 9.5f, COLOR_MUTED, false);
        d.setLineSpacing(0, 1.1f);
        LinearLayout.LayoutParams dlp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        dlp.setMargins(0, dp(2), 0, 0);
        card.addView(d, dlp);
        return card;
    }

    private LinearLayout fieldRow(EditText[] fields, Button button) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        for (EditText f : fields) {
            LinearLayout.LayoutParams flp = new LinearLayout.LayoutParams(
                    0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            flp.setMargins(dp(2), 0, dp(2), 0);
            row.addView(f, flp);
        }
        if (button != null) {
            LinearLayout.LayoutParams blp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            blp.setMargins(dp(3), 0, dp(2), 0);
            row.addView(button, blp);
        }
        return row;
    }

    private void addSettingRow(LinearLayout parent, String label, EditText field,
                               String buttonText, View.OnClickListener listener) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        TextView l = text(label, 10.5f, COLOR_MUTED, false);
        row.addView(l, new LinearLayout.LayoutParams(dp(78), ViewGroup.LayoutParams.WRAP_CONTENT));

        LinearLayout.LayoutParams flp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        flp.setMargins(dp(5), 0, dp(5), 0);
        row.addView(field, flp);

        Button b = smallButton(buttonText, listener);
        row.addView(b, new LinearLayout.LayoutParams(dp(58), ViewGroup.LayoutParams.WRAP_CONTENT));
        parent.addView(row, matchWrapLp(0, 4, 0, 0));
    }

    private LinearLayout metricRow() {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        return row;
    }

    private TextView addMetricTile(LinearLayout row, String labelText) {
        LinearLayout tile = new LinearLayout(this);
        tile.setOrientation(LinearLayout.VERTICAL);
        tile.setBackground(rounded(COLOR_CARD, COLOR_STROKE, 9f));
        tile.setPadding(dp(7), dp(6), dp(7), dp(7));

        TextView label = text(labelText, 8.5f, COLOR_MUTED, false);
        label.setSingleLine(true);
        TextView value = text("--", 15f, COLOR_TEXT, true);
        value.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        value.setSingleLine(true);
        tile.addView(label);
        tile.addView(value);

        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        lp.setMargins(dp(2), dp(2), dp(2), dp(2));
        row.addView(tile, lp);
        return value;
    }

    private TextView sectionTitle(String title) {
        return text(title, 13f, COLOR_CYAN, true);
    }

    private EditText newField(String hint, String defaultValue) {
        EditText field = new EditText(this);
        field.setHint(hint);
        field.setText(defaultValue);
        field.setTextSize(12.5f);
        field.setTextColor(COLOR_TEXT);
        field.setHintTextColor(COLOR_MUTED);
        field.setBackground(rounded(COLOR_CARD2, COLOR_STROKE, 8f));
        field.setPadding(dp(9), dp(7), dp(9), dp(7));
        field.setSingleLine(true);
        field.setSelectAllOnFocus(true);
        field.setInputType(InputType.TYPE_CLASS_NUMBER
                | InputType.TYPE_NUMBER_FLAG_DECIMAL
                | InputType.TYPE_NUMBER_FLAG_SIGNED);
        return field;
    }

    private Button button(String label, int fill, int stroke, int textColor, float textSize,
                          View.OnClickListener listener) {
        Button b = new Button(this);
        b.setText(label);
        b.setAllCaps(false);
        b.setTextSize(textSize);
        b.setTextColor(textColor);
        b.setBackground(rounded(fill, stroke, 9f));
        b.setPadding(dp(9), dp(6), dp(9), dp(6));
        b.setMinWidth(0);
        b.setMinimumWidth(0);
        b.setMinHeight(0);
        b.setMinimumHeight(0);
        b.setOnClickListener(listener);
        return b;
    }

    private Button smallButton(String label, View.OnClickListener listener) {
        return button(label, COLOR_CARD2, COLOR_STROKE, COLOR_CYAN, 10.5f, listener);
    }

    private GradientDrawable rounded(int fill, int stroke, float radiusDp) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setStroke(dp(1), stroke);
        g.setCornerRadius(dp(radiusDp));
        return g;
    }

    private TextView text(String value, float sp, int color, boolean bold) {
        TextView tv = new TextView(this);
        tv.setText(value);
        tv.setTextSize(sp);
        tv.setTextColor(color);
        if (bold) {
            tv.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        }
        return tv;
    }

    private int dp(float value) {
        return (int) (value * getResources().getDisplayMetrics().density + 0.5f);
    }

    private LinearLayout.LayoutParams matchWrapLp(int left, int top, int right, int bottom) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.setMargins(dp(left), dp(top), dp(right), dp(bottom));
        return lp;
    }

    private LinearLayout.LayoutParams wrapWeightLp(float weight, int horizontalMargin) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, weight);
        lp.setMargins(dp(horizontalMargin), 0, dp(horizontalMargin), 0);
        return lp;
    }

    private LinearLayout.LayoutParams wrapLp(int horizontalMargin) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.setMargins(dp(horizontalMargin), 0, dp(horizontalMargin), 0);
        return lp;
    }

    private void selectMainTab(int index) {
        selectedMainTab = index;
        if (mainContents == null) {
            return;
        }
        for (int i = 0; i < mainContents.length; i++) {
            mainContents[i].setVisibility(i == index ? View.VISIBLE : View.GONE);
        }
        for (int i = 0; i < mainTabs.length; i++) {
            boolean selected = i == index;
            mainTabs[i].setBackground(rounded(selected ? Color.parseColor("#0F2A3A") : COLOR_CARD,
                    selected ? COLOR_CYAN : COLOR_STROKE, 9f));
            mainTabs[i].setTextColor(selected ? COLOR_CYAN : COLOR_MUTED);
        }
    }

    private void selectChannelTab(int index) {
        if (index < 0 || index >= CHANNEL_GROUPS.length) {
            return;
        }
        selectedChannelTab = index;
        int[] channels = CHANNEL_GROUPS[index];
        if (scopeView != null) {
            scopeView.setVisibleChannels(channels);
        }
        if (channelTabs != null) {
            for (int i = 0; i < channelTabs.length; i++) {
                boolean selected = i == index;
                channelTabs[i].setBackground(rounded(selected ? Color.parseColor("#0D3644") : COLOR_CARD2,
                        selected ? COLOR_CYAN : COLOR_STROKE, 9f));
                channelTabs[i].setTextColor(selected ? COLOR_CYAN : COLOR_MUTED);
            }
        }
        SpannableStringBuilder legend = new SpannableStringBuilder();
        for (int i = 0; i < channels.length; i++) {
            if (i > 0) {
                legend.append("   ");
            }
            int channel = channels[i];
            int start = legend.length();
            legend.append(ScopeView.LABELS[channel]).append(" (").append(ScopeView.UNITS[channel]).append(")");
            legend.setSpan(new ForegroundColorSpan(ScopeView.COLORS[channel]), start, legend.length(),
                    Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        }
        if (tvLegend != null) {
            tvLegend.setText(legend);
        }
    }

    private void selectHistoryChannelTab(int index) {
        if (index < 0 || index >= CHANNEL_GROUPS.length) {
            return;
        }
        selectedHistoryChannelTab = index;
        int[] channels = CHANNEL_GROUPS[index];
        if (historyScopeView != null) {
            historyScopeView.setVisibleChannels(channels);
        }
        if (historyChannelTabs != null) {
            for (int i = 0; i < historyChannelTabs.length; i++) {
                boolean selected = i == index;
                historyChannelTabs[i].setBackground(rounded(
                        selected ? Color.parseColor("#0D3644") : COLOR_CARD2,
                        selected ? COLOR_CYAN : COLOR_STROKE, 9f));
                historyChannelTabs[i].setTextColor(selected ? COLOR_CYAN : COLOR_MUTED);
            }
        }
        SpannableStringBuilder legend = new SpannableStringBuilder();
        for (int i = 0; i < channels.length; i++) {
            if (i > 0) {
                legend.append("   ");
            }
            int channel = channels[i];
            int start = legend.length();
            legend.append(ScopeView.LABELS[channel]).append(" (")
                    .append(ScopeView.UNITS[channel]).append(")");
            legend.setSpan(new ForegroundColorSpan(ScopeView.COLORS[channel]), start,
                    legend.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        }
        if (tvHistoryLegend != null) {
            tvHistoryLegend.setText(legend);
        }
    }

    private void setupBluetooth() {
        BluetoothManager manager = (BluetoothManager) getSystemService(Context.BLUETOOTH_SERVICE);
        adapter = manager != null ? manager.getAdapter() : null;
        bt = new BluetoothSppService(adapter);
        btListener = new BluetoothSppService.Listener() {
            @Override
            public void onConnected(final String name) {
                if (destroyed) {
                    return;
                }
                uiHandler.post(new Runnable() {
                    @Override
                    public void run() {
                        connected = true;
                        connecting = false;
                        disconnecting = false;
                        connectedName = name == null ? "" : name;
                        updateConnectionUi();
                        appendLog("已连接 " + connectedName);
                        sendCommand("FOC STREAM " + streamRate);
                        sendCommand("FOC STATUS");
                    }
                });
            }

            @Override
            public void onDisconnected(final String reason) {
                if (destroyed) {
                    return;
                }
                uiHandler.post(new Runnable() {
                    @Override
                    public void run() {
                        connected = false;
                        connecting = false;
                        disconnecting = false;
                        updateConnectionUi();
                        appendLog("断开: " + reason);
                    }
                });
            }

            @Override
            public void onTelemetry(final FocProtocol.Telemetry telemetry) {
                if (destroyed) {
                    return;
                }
                uiHandler.post(new Runnable() {
                    @Override
                    public void run() {
                        handleTelemetry(telemetry);
                    }
                });
            }

            @Override
            public void onLine(final String line) {
                if (destroyed) {
                    return;
                }
                uiHandler.post(new Runnable() {
                    @Override
                    public void run() {
                        appendLog("< " + line);
                    }
                });
            }
        };
    }

    private void ensureBtPermission(Runnable action) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S
                && checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT)
                != PackageManager.PERMISSION_GRANTED) {
            pendingPermissionAction = action;
            requestPermissions(new String[]{Manifest.permission.BLUETOOTH_CONNECT}, REQ_BT_CONNECT);
            return;
        }
        if (action != null) {
            action.run();
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions,
                                           int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode != REQ_BT_CONNECT) {
            return;
        }
        Runnable action = pendingPermissionAction;
        pendingPermissionAction = null;
        if (grantResults.length > 0 && grantResults[0] == PackageManager.PERMISSION_GRANTED) {
            if (action != null) {
                action.run();
            }
        } else {
            toast("需要蓝牙连接权限才能连接 JDY-31");
        }
    }

    private void onConnectClicked() {
        if (connecting || disconnecting) {
            return;
        }
        if (connected) {
            disconnecting = true;
            updateConnectionUi();
            appendLog("正在停止电机并断开...");
            if (bt != null) {
                bt.disconnectGracefully();
            }
            return;
        }
        ensureBtPermission(this::showDeviceChooser);
    }

    private void showDeviceChooser() {
        if (adapter == null) {
            toast("此设备不支持蓝牙");
            return;
        }
        if (!adapter.isEnabled()) {
            toast("请先打开手机蓝牙");
            return;
        }
        Set<BluetoothDevice> bonded;
        try {
            bonded = adapter.getBondedDevices();
        } catch (SecurityException e) {
            toast("缺少蓝牙权限");
            return;
        }
        if (bonded == null || bonded.isEmpty()) {
            toast("没有已配对设备，请先在系统蓝牙中配对 JDY-31");
            return;
        }
        final List<BluetoothDevice> devices = new ArrayList<>(bonded);
        Collections.sort(devices, new Comparator<BluetoothDevice>() {
            @Override
            public int compare(BluetoothDevice a, BluetoothDevice b) {
                String na = safeDeviceName(a);
                String nb = safeDeviceName(b);
                boolean ja = na.toUpperCase(Locale.US).contains("JDY");
                boolean jb = nb.toUpperCase(Locale.US).contains("JDY");
                if (ja != jb) {
                    return ja ? -1 : 1;
                }
                return na.compareToIgnoreCase(nb);
            }
        });
        CharSequence[] items = new CharSequence[devices.size()];
        for (int i = 0; i < devices.size(); i++) {
            BluetoothDevice d = devices.get(i);
            items[i] = safeDeviceName(d) + "  [" + safeDeviceAddress(d) + "]";
        }
        new AlertDialog.Builder(this)
                .setTitle("选择已配对的 JDY-31")
                .setItems(items, (dialog, which) -> connectTo(devices.get(which)))
                .setNegativeButton("取消", null)
                .show();
    }

    private String safeDeviceName(BluetoothDevice device) {
        try {
            String name = device.getName();
            if (name != null && name.length() > 0) {
                return name;
            }
        } catch (SecurityException ignored) {
        }
        return safeDeviceAddress(device);
    }

    private String safeDeviceAddress(BluetoothDevice device) {
        try {
            String address = device.getAddress();
            if (address != null && address.length() > 0) {
                return address;
            }
        } catch (SecurityException ignored) {
        }
        return "??:??:??:??:??:??";
    }

    private void connectTo(BluetoothDevice device) {
        if (device == null || bt == null) {
            return;
        }
        connecting = true;
        updateConnectionUi();
        appendLog("正在连接 " + safeDeviceName(device) + "...");
        bt.connect(device, btListener);
    }

    private void updateConnectionUi() {
        if (tvConn == null || btnConnect == null) {
            return;
        }
        if (connecting) {
            tvConn.setText("正在连接蓝牙...");
            btnConnect.setText("连接中...");
            btnConnect.setBackground(rounded(COLOR_CARD, COLOR_AMBER, 9f));
            btnConnect.setTextColor(COLOR_AMBER);
        } else if (disconnecting) {
            tvConn.setText("正在停止电机并断开...");
            btnConnect.setText("断开中...");
            btnConnect.setBackground(rounded(COLOR_CARD, COLOR_AMBER, 9f));
            btnConnect.setTextColor(COLOR_AMBER);
        } else if (connected) {
            tvConn.setText("已连接 " + connectedName + " · " + streamRate + " Hz");
            btnConnect.setText("断开");
            btnConnect.setBackground(rounded(COLOR_CARD, COLOR_RED, 9f));
            btnConnect.setTextColor(COLOR_RED);
        } else {
            tvConn.setText("未连接 · 请先在系统蓝牙中配对 JDY-31");
            btnConnect.setText("连接 JDY-31");
            btnConnect.setBackground(rounded(COLOR_CARD, COLOR_CYAN, 9f));
            btnConnect.setTextColor(COLOR_CYAN);
        }
    }

    private void handleTelemetry(FocProtocol.Telemetry t) {
        if (scopeView == null && historyScopeView == null) {
            return;
        }
        float torque = kt * t.iq;
        float[] values = {
                t.ia, t.ib, t.ic, t.id, t.iq, t.iqRef, t.vd, t.vq,
                t.speedRpm, t.mechanicalDeg, t.electricalDeg,
                t.dutyA, t.dutyB, t.dutyC, torque
        };
        long now = SystemClock.uptimeMillis();
        if (scopeView != null) {
            scopeView.push(values, now);
        }
        if (historyScopeView != null) {
            historyScopeView.push(values, now);
        }

        currentDir = t.direction;
        updateDirButton();

        if (now - lastMetricUpdateMs < 90L) {
            return;
        }
        lastMetricUpdateMs = now;

        if (metricValues != null) {
            metricValues[0].setText(fmt(t.speedRpm, 1));
            metricValues[1].setText(fmt(t.mechanicalDeg, 2));
            metricValues[2].setText(fmt(torque, 4));
            metricValues[3].setText(fmt(t.iq, 3));
            metricValues[4].setText(fmt(t.id, 3));
            metricValues[5].setText(fmt(t.vbus, 2));
            metricValues[6].setText(fmt(t.electricalDeg, 1));
            metricValues[7].setText(FocProtocol.modeName(t.mode));
            metricValues[8].setText(targetText(t.mode, t.target));
            metricValues[9].setText(t.direction > 0 ? "+1" : "-1");
            metricValues[10].setText(String.valueOf(t.polePairs));
            metricValues[11].setText(fmt(t.currentLimit, 2));
        }
        syncSetupFields(t);

        String encoderField;
        int fieldStatus = t.encoderStatus & 0x03;
        if (fieldStatus == 0) {
            encoderField = "磁场正常";
        } else if (fieldStatus == 1) {
            encoderField = "磁场过强";
        } else if (fieldStatus == 2) {
            encoderField = "磁场过弱";
        } else {
            encoderField = "编码器状态异常";
        }
        if ((t.encoderStatus & 0x04) != 0) {
            encoderField += " · 按下";
        }
        if ((t.encoderStatus & 0x08) != 0) {
            encoderField += " · 超速";
        }

        String driveText = (t.calibrated() ? "校准✓" : "校准—")
                + "  " + (t.aligned() ? "对齐✓" : "对齐—")
                + "  " + (t.encoderValid() ? "ENC✓" : "ENC—")
                + "  " + encoderField;
        if (tvDrive != null) {
            tvDrive.setText(driveText);
            boolean allGood = t.calibrated() && t.aligned() && t.encoderValid()
                    && fieldStatus == 0 && (t.encoderStatus & 0x08) == 0;
            boolean encBad = !t.encoderValid();
            tvDrive.setTextColor(encBad ? COLOR_RED : (allGood ? COLOR_GREEN : COLOR_AMBER));
        }
    }

    private String targetText(int mode, float target) {
        switch (mode) {
            case FocProtocol.MODE_OPEN:
                return fmt(target, 1) + " Hz";
            case FocProtocol.MODE_TORQUE:
                return fmt(target, 2) + " A";
            case FocProtocol.MODE_SPEED:
                return fmt(target, 0) + " rpm";
            case FocProtocol.MODE_POS:
                return fmt(target, 1) + "°";
            default:
                return "--";
        }
    }

    private void syncSetupFields(FocProtocol.Telemetry t) {
        setFieldIfChanged(etPp, String.valueOf(t.polePairs));
        setFieldIfChanged(etLimit, fmt(t.currentLimit, 2));
        setFieldIfChanged(etVbus, fmt(t.vbus, 2));
        setFieldIfChanged(etDir, String.valueOf(t.direction));
    }

    private void setFieldIfChanged(EditText field, String value) {
        if (field == null || field.isFocused()) {
            return;
        }
        if (!value.equals(field.getText().toString())) {
            field.setText(value);
        }
    }

    private void updateDirButton() {
        if (btnDirToggle != null) {
            btnDirToggle.setText("方向 " + (currentDir > 0 ? "+1" : "-1"));
        }
    }

    private void confirmDirectionChange() {
        final int next = currentDir > 0 ? -1 : 1;
        new AlertDialog.Builder(this)
                .setTitle("改变编码器方向")
                .setMessage("固件会停止电机并使当前编码器对齐失效，之后需要重新 ALIGN。继续吗？")
                .setPositiveButton("继续", (dialog, which) -> sendCommand("FOC DIR " + next))
                .setNegativeButton("取消", null)
                .show();
    }

    private void startOpenLoop() {
        float hz = parseFloatField(etOpenHz, "频率");
        float amps = parseFloatField(etOpenA, "电流");
        if (Float.isNaN(hz) || Float.isNaN(amps)) {
            return;
        }
        sendCommand("FOC OPEN " + wireFloat(hz) + " " + wireFloat(amps));
    }

    private void startTorque() {
        float amps = parseFloatField(etTorque, "Iq 电流");
        if (Float.isNaN(amps)) {
            return;
        }
        sendCommand("FOC TORQUE " + wireFloat(amps));
    }

    private void startSpeed() {
        float rpm = parseFloatField(etSpeed, "转速");
        if (Float.isNaN(rpm)) {
            return;
        }
        sendCommand("FOC SPEED " + wireFloat(rpm));
    }

    private void startPosition() {
        float degrees = parseFloatField(etPos, "目标角度");
        if (Float.isNaN(degrees)) {
            return;
        }
        sendCommand("FOC POS " + wireFloat(degrees));
    }

    private void setPolePairs() {
        int value = parseIntField(etPp, "极对数", 1, 32);
        if (value != Integer.MIN_VALUE) {
            sendCommand("FOC PP " + value);
        }
    }

    private void setCurrentLimit() {
        float value = parseFloatField(etLimit, "电流上限");
        if (!Float.isNaN(value)) {
            sendCommand("FOC LIMIT " + wireFloat(value));
        }
    }

    private void setVbus() {
        float value = parseFloatField(etVbus, "母线电压");
        if (!Float.isNaN(value)) {
            sendCommand("FOC VBUS " + wireFloat(value));
        }
    }

    private void setOffset() {
        float value = parseFloatField(etOffset, "角度偏移");
        if (!Float.isNaN(value)) {
            sendCommand("FOC OFFSET " + wireFloat(value));
        }
    }

    private void setDirection() {
        int value = parseIntField(etDir, "方向", -1, 1);
        if (value != Integer.MIN_VALUE) {
            if (value != 1 && value != -1) {
                toast("方向只能是 1 或 -1");
                return;
            }
            sendCommand("FOC DIR " + value);
        }
    }

    private void setStreamRate() {
        int value = parseIntField(etStream, "遥测频率", 0, 200);
        if (value != Integer.MIN_VALUE) {
            streamRate = value;
            sendCommand("FOC STREAM " + value);
            updateConnectionUi();
        }
    }

    private void setVofaRate() {
        int value = parseIntField(etVofa, "VOFA 输出频率", 0, 1000);
        if (value != Integer.MIN_VALUE) {
            sendCommand("FOC VOFA " + value);
        }
    }

    private void applyKt() {
        float value = parseFloatField(etKt, "Kt");
        if (Float.isNaN(value) || value <= 0f) {
            if (!Float.isNaN(value)) {
                toast("Kt 必须大于 0");
            }
            return;
        }
        kt = value;
        toast("Kt 已设为 " + wireFloat(value) + " N·m/A");
    }

    private float parseFloatField(EditText field, String name) {
        String raw = fieldValue(field);
        if (raw.isEmpty()) {
            toast("请输入" + name);
            return Float.NaN;
        }
        try {
            return Float.parseFloat(raw);
        } catch (NumberFormatException e) {
            toast(name + " 格式不正确");
            return Float.NaN;
        }
    }

    private int parseIntField(EditText field, String name, int min, int max) {
        String raw = fieldValue(field);
        if (raw.isEmpty()) {
            toast("请输入" + name);
            return Integer.MIN_VALUE;
        }
        try {
            int value = Integer.parseInt(raw);
            if (value < min || value > max) {
                toast(name + " 范围应为 " + min + " ~ " + max);
                return Integer.MIN_VALUE;
            }
            return value;
        } catch (NumberFormatException e) {
            toast(name + " 格式不正确");
            return Integer.MIN_VALUE;
        }
    }

    private String fieldValue(EditText field) {
        if (field == null) {
            return "";
        }
        return field.getText().toString().trim().replace(',', '.');
    }

    private String wireFloat(float value) {
        if (value == Math.rint(value)) {
            return String.format(Locale.US, "%.0f", value);
        }
        return String.format(Locale.US, "%.4f", value);
    }

    private void sendCommand(String command) {
        if (bt == null || !bt.isConnected()) {
            toast("未连接蓝牙");
            appendLog("未连接，命令未发送: " + command);
            return;
        }
        if (!bt.sendCommand(command)) {
            toast("发送失败");
            return;
        }
        appendLog("> " + command);
    }

    private void appendLog(String line) {
        if (line == null) {
            return;
        }
        if (logLines.size() >= 9) {
            logLines.removeFirst();
        }
        logLines.addLast(line);
        if (tvLog != null) {
            tvLog.setText(TextUtils.join("\n", logLines));
        }
    }

    private void toast(String message) {
        Toast.makeText(this, message, Toast.LENGTH_SHORT).show();
    }

    private String fmt(float value, int decimals) {
        return String.format(Locale.US, "%." + decimals + "f", value);
    }
}
