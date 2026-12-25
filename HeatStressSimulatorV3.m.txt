function HeatStressSimulator
% HEATSTRESSSIMULATOR  Simulation of the Personalised Heat Stress Monitoring System
% Group BitsyDB - ECC3313 Embedded Systems Design
%
% HOW TO RUN: save as HeatStressSimulator.m, then type  HeatStressSimulator  in the
% MATLAB Command Window. No toolboxes needed (MATLAB R2020a or newer recommended).
%
% Every sensor is a slider/checkbox you control. The "firmware" logic from your
% Figure 2/3 flowcharts runs once per tick (every 0.5 s of real time = 1 s of
% simulated time; the RTC and battery advance 60 s per tick as a time-lapse).

%% ===================== 1. SETTINGS (change thresholds here) =====================
P.wbgtWarn    = 28;     % deg C  WBGT warning   (see DOSH / ISO 7243 for your work level)
P.wbgtDanger  = 31;     % deg C  WBGT danger
P.hrWarn      = 0.85;   % fraction of max HR (220 - age)
P.hrDanger    = 0.95;
P.spo2Warn    = 94;     % %
P.spo2Danger  = 90;     % %
P.gasWarn     = 200;    % ppm (MQ-135 is not calibrated, relative value only)
P.gasDanger   = 400;
P.tiltLimit   = 45;     % deg  bad posture if tilt above this ...
P.tiltTime    = 10;     % ... for this many ticks in a row
P.idleLimit   = 5;      % ticks of no motion before deep sleep
P.motionThr   = 0.05;   % activity level treated as "no movement"
P.tgCooldown  = 20;     % ticks between repeated Telegram alerts
P.manDownTilt = 89;     % deg  counts as "lying flat" (slider maximum is 90)
P.manDownTime = 30;     % ticks (= simulated seconds) of vibration before the buzzer starts
% Power model (assumed values - replace with your datasheet / measured ones)
P.battCap     = 2000;   % mAh LiPo capacity
P.panelWatt   = 0.5;    % W peak of the small 5 V solar panel
P.chgEff      = 0.8;    % charger efficiency (CN3065 / BQ25570)
P.battDt      = 60;     % seconds of RTC/battery time simulated per tick (time-lapse)
P.I_awake     = 100;    % mA MCU + sensors awake
P.I_wifi      = 50;     % mA extra while Wi-Fi connected
P.I_motor     = 70;     % mA vibration motor on
P.I_buzzer    = 25;     % mA buzzer on
P.I_sleep     = 0.5;    % mA deep sleep
P.I_rtc       = 0.2;    % mA DS3231 RTC module (always on, even in deep sleep)
P.startTime   = datetime(2026,12,17,8,0,0);  % RTC start date/time (change freely)
P.buzzFreq    = 2700;   % Hz  typical active piezo buzzer pitch

N = 120;                % history length for plots (number of ticks shown)

%% ===================== 2. STATE VARIABLES =====================
S.t = 0; S.idle = 0; S.badTilt = 0; S.fall = false; S.manDown = 0;
S.lastTG = -inf; S.lastSentLevel = 0;
S.batt  = 0.7*P.battCap;          % proposed design battery (mAh)
S.battB = 0.7*P.battCap;          % comparison battery: always awake, no solar
S.used = 0; S.usedB = 0; S.sleepTicks = 0;
S.clock = P.startTime;            % simulated RTC (DS3231)
histNames = {'hr','spo2','T','RH','wbgt','gas','tilt','mot','batt','battB'};
for k = 1:numel(histNames), H.(histNames{k}) = nan(1,N); end
logLines = {};

% Buzzer sound (a short 2.7 kHz beep, played once per tick while the buzzer is on)
fsAudio = 22050; tt = 0:1/fsAudio:0.2;
beepWave = 0.3*sign(sin(2*pi*P.buzzFreq*tt));
try, beeper = audioplayer(beepWave,fsAudio); catch, beeper = []; end

%% ===================== 3. BUILD THE WINDOW =====================
fig = uifigure('Name','Heat Stress Monitor Simulator','Position',[30 30 1160 740]);

inPanel = uipanel(fig,'Title','SENSOR INPUTS (you control these)','Position',[10 10 370 720]);

% slider definitions: label, min, max, start value
defs = { ...
 'MAX30102 - Heart rate (bpm)',          40, 200,  75;
 'MAX30102 - SpO2 (%)',                  70, 100,  98;
 'BME280 - Air temperature (deg C)',     20,  50,  30;
 'BME280 - Relative humidity (%)',       20, 100,  60;
 'Radiant heat offset (globe - air, C)',  0,  15,   3;
 'MQ-135 - Gas level (ppm, relative)',    0,1000,  50;
 'MPU6050 - Spine tilt angle (deg)',      0,  90,  10;
 'MPU6050 - Movement/activity (0-1)',     0,   1, 0.5;
 'Solar irradiance (W/m^2)',              0,1000, 600};

sld = gobjects(1,size(defs,1));
val = gobjects(1,size(defs,1));
for i = 1:size(defs,1)
    y = 635 - 56*(i-1);
    uilabel(inPanel,'Text',defs{i,1},'FontWeight','bold','Position',[10 y+22 300 20]);
    sld(i) = uislider(inPanel,'Limits',[defs{i,2} defs{i,3}],'Value',defs{i,4}, ...
                      'Position',[15 y+8 255 3]);
    val(i) = uilabel(inPanel,'Text',sprintf('%.1f',defs{i,4}),'Position',[290 y-2 70 22]);
    sld(i).ValueChangingFcn = @(s,e) sliderMoved(i,e.Value);
    sld(i).ValueChangedFcn  = @(s,e) sliderMoved(i,s.Value);
end

uilabel(inPanel,'Text','Worker age (years)','Position',[10 118 130 22]);
ageField  = uieditfield(inPanel,'numeric','Value',21,'Limits',[16 70],'Position',[150 118 60 22]);
wifiBox   = uicheckbox(inPanel,'Text','Wi-Fi / MQTT connected','Value',true,'Position',[10 90 200 22]);
noiseBox  = uicheckbox(inPanel,'Text','Sensor noise','Value',false,'Position',[10 65 130 22]);
buzzerBox = uicheckbox(inPanel,'Text','Buzzer sound','Value',true,'Position',[150 65 130 22]);
pauseBtn  = uibutton(inPanel,'state','Text','Pause','Position',[230 90 110 24]);
uibutton(inPanel,'push','Text','Simulate FALL','Position',[10 18 105 30], ...
         'BackgroundColor',[1 0.8 0.8],'ButtonPushedFcn',@(~,~)doFall());
uibutton(inPanel,'push','Text','Reset alarms','Position',[125 18 105 30], ...
         'ButtonPushedFcn',@(~,~)doReset());
uibutton(inPanel,'push','Text','Clear log','Position',[240 18 105 30], ...
         'ButtonPushedFcn',@(~,~)clearLog());

% --- 3 x 3 grid of plots: every sensor value + battery
L.hr   = makePlot(1,1,'Heart rate (bpm) - MAX30102',[40 200],[0 0 0.8]);
[L.spo2,axSp] = makePlot(2,1,'SpO2 (%) - MAX30102',[70 100],[0.5 0 0.7]);
yline(axSp,P.spo2Warn,'--','Warn','Color',[0.9 0.6 0]);
yline(axSp,P.spo2Danger,'--','Danger','Color','r');
L.T    = makePlot(3,1,'Air temperature (deg C) - BME280',[20 50],[0.9 0.4 0]);
L.RH   = makePlot(1,2,'Humidity (%) - BME280',[0 100],[0 0.5 0.8]);
[L.wbgt,axW] = makePlot(2,2,'WBGT (deg C) - calculated',[20 45],[0.8 0 0]);
yline(axW,P.wbgtWarn,'--','Warn','Color',[0.9 0.6 0]);
yline(axW,P.wbgtDanger,'--','Danger','Color','r');
[L.gas,axG] = makePlot(3,2,'Gas level (ppm) - MQ-135',[0 1000],[0.4 0.4 0.4]);
yline(axG,P.gasWarn,'--','Warn','Color',[0.9 0.6 0]);
yline(axG,P.gasDanger,'--','Danger','Color','r');
[L.tilt,axT] = makePlot(1,3,'Tilt angle (deg) - MPU6050',[0 90],[0 0.6 0.6]);
yline(axT,P.tiltLimit,'--','Limit','Color','r');
[L.mot,axM] = makePlot(2,3,'Movement (0-1) - MPU6050',[0 1],[0.3 0.3 0.8]);
yline(axM,P.motionThr,'--','Sleep','Color','r');
[L.batt,axB] = makePlot(3,3,'Battery (%)',[0 100],[0 0.6 0]);
L.battB = plot(axB,1:N,nan(1,N),'Color',[0.8 0 0],'LineWidth',1.4,'LineStyle','--');
legend(axB,[L.batt L.battB],{'Proposed','Always-on'},'Location','southwest','FontSize',8);

% --- device outputs (the wearable itself)
outPanel = uipanel(fig,'Title','DEVICE OUTPUTS','Position',[390 108 370 118]);
ledText = uitextarea(outPanel,'Editable','off','FontName','Courier New','FontSize',11, ...
                     'Position',[10 30 350 62],'BackgroundColor',[0.05 0.1 0.05], ...
                     'FontColor',[0.3 1 0.3]);
lampX = [10 95 200 285]; lampName = {'ALERT','VIBRATION','BUZZER','WI-FI'};
lamp = gobjects(1,4);
for k = 1:4
    lamp(k) = uilamp(outPanel,'Position',[lampX(k) 5 20 20],'Color',[0.6 0.6 0.6]);
    uilabel(outPanel,'Text',lampName{k},'Position',[lampX(k)+24 4 80 22]);
end

% --- RTC + battery comparison
statPanel = uipanel(fig,'Title','RTC + BATTERY COMPARISON','Position',[770 108 370 118]);
statsLabel = uilabel(statPanel,'Text',{'RTC starting...'},'FontName','Courier New', ...
                     'FontSize',11,'VerticalAlignment','top','Position',[8 2 354 94]);

% --- event log (small)
uilabel(fig,'Text','Event log: MQTT + Telegram (newest first)', ...
        'FontWeight','bold','Position',[390 82 500 22]);
logArea = uitextarea(fig,'Editable','off','FontName','Courier New','FontSize',10, ...
                     'Position',[390 10 750 70]);

%% ===================== 4. TIMER (runs the firmware loop) =====================
tm = timer('ExecutionMode','fixedSpacing','Period',0.5,'BusyMode','drop', ...
           'TimerFcn',@(~,~)tickSafe());
fig.CloseRequestFcn = @(~,~)closeApp();
addLog('Simulation started.');
start(tm);

%% ===================== 5. NESTED FUNCTIONS =====================
    function [ln,ax] = makePlot(col,row,ttl,yl,clr)
        % creates one small axes in the 3x3 grid and returns the line handle
        x0 = 390 + (col-1)*250;
        y0 = 564 - (row-1)*162;
        ax = uiaxes(fig,'Position',[x0 y0 246 156]);
        title(ax,ttl,'FontSize',10);
        ax.FontSize = 9;
        grid(ax,'on'); hold(ax,'on');
        xlim(ax,[1 N]); ylim(ax,yl);
        ln = plot(ax,1:N,nan(1,N),'Color',clr,'LineWidth',1.4);
    end

    function sliderMoved(i,v)
        val(i).Text = sprintf('%.1f',v);
    end

    function tickSafe()
        try
            tick();
        catch err
            disp(err.message);
        end
    end

    function pushH(name,v)
        H.(name) = [H.(name)(2:end) v];
    end

    function tick()
        if ~isvalid(fig) || pauseBtn.Value, return; end
        S.t = S.t + 1;
        S.clock = S.clock + seconds(P.battDt);   % RTC advances with the time-lapse

        % ---------- READ SENSORS ----------
        hr = sld(1).Value;   spo2 = sld(2).Value;
        T  = sld(3).Value;   RH   = sld(4).Value;   offs = sld(5).Value;
        gas= sld(6).Value;   tilt = sld(7).Value;   mot  = sld(8).Value;
        sun= sld(9).Value;
        if noiseBox.Value
            hr = hr + 2*randn;           spo2 = min(100, spo2 + 0.5*randn);
            T  = T + 0.2*randn;          RH   = min(100, max(1, RH + randn));
            gas= max(0, gas + 5*randn);  tilt = max(0, tilt + 1.5*randn);
        end
        wifi = wifiBox.Value;

        % ---------- MAN-DOWN CHECK: lying at ~90 deg with no movement ----------
        % (uses the slider value directly; real firmware would average the IMU readings)
        if sld(7).Value >= P.manDownTilt && mot < P.motionThr
            S.manDown = S.manDown + 1;      % counts seconds of lying still
        else
            S.manDown = 0;
        end

        % ---------- MOTION INTERRUPT / DEEP SLEEP ----------
        % (never sleeps while a man-down countdown is running)
        if mot < P.motionThr && ~S.fall && S.manDown == 0
            S.idle = S.idle + 1;
        else
            S.idle = 0;
        end
        asleep = S.idle >= P.idleLimit;

        level = 0; reasons = {}; motorOn = false; buzzOn = false; wbgt = NaN;
        if asleep
            loadmA = P.I_sleep;
            ledText.Value = {'** DEEP SLEEP **','Waiting for motion','interrupt (MPU6050)','Display OFF'};
        else
            % ---------- PROCESS DATA ----------
            % WBGT (indoor): 0.7*Tnwb + 0.3*Tg.  Tnwb approximated with Stull wet-bulb
            % formula from BME280 temp + humidity; Tg = air temp + radiant offset.
            Tw = T*atan(0.151977*sqrt(RH+8.313659)) + atan(T+RH) - atan(RH-1.676331) ...
                 + 0.00391838*RH^1.5*atan(0.023101*RH) - 4.686035;
            Tg = T + offs;
            wbgt = 0.7*Tw + 0.3*Tg;

            hrMax = 220 - ageField.Value;
            hrPct = hr / hrMax;

            lv = zeros(1,7);
            lv(1) = (hrPct >= P.hrWarn)    + (hrPct >= P.hrDanger);
            lv(2) = (spo2  <  P.spo2Warn)  + (spo2  <  P.spo2Danger);
            lv(3) = (wbgt  >= P.wbgtWarn)  + (wbgt  >= P.wbgtDanger);
            lv(4) = (gas   >= P.gasWarn)   + (gas   >= P.gasDanger);
            if tilt > P.tiltLimit, S.badTilt = S.badTilt + 1; else, S.badTilt = 0; end
            lv(5) = (S.badTilt >= P.tiltTime) && S.manDown == 0;
            lv(6) = 2*S.fall;
            % Man-down special case: phase 1 = first 30 s (WARNING), phase 2 = after (DANGER)
            lv(7) = (S.manDown >= 1) + (S.manDown > P.manDownTime);
            manPhase = 0;
            if S.manDown >= 1,               manPhase = 1; end
            if S.manDown > P.manDownTime,    manPhase = 2; end
            if S.manDown == 1
                addLog(sprintf('[IMU] Tilt 90 deg + no movement: vibration for %d s',P.manDownTime));
            elseif S.manDown == P.manDownTime + 1
                addLog('[IMU] Still no movement after countdown: BUZZER ON');
            end
            names = {'High heart rate','Low SpO2','Heat stress (WBGT)', ...
                     'Hazardous gas','Bad posture','FALL DETECTED', ...
                     'MAN DOWN (lying still)'};
            for k = 1:7
                if lv(k) > 0
                    reasons{end+1} = sprintf('%s (L%d)',names{k},lv(k)); %#ok<AGROW>
                end
            end
            level = max(lv);
            lvOther = max(lv(1:6));             % all hazards except man-down

            % ---------- OUTPUTS ----------
            if lvOther == 2
                motorOn = true;  buzzOn = true;
            elseif lvOther == 1
                motorOn = mod(S.t,2) == 0;      % pulsing vibration for warnings
            end
            % Man-down special case: steady vibration for 30 s (WARNING), then buzzer (DANGER)
            if manPhase == 1
                motorOn = true;
            elseif manPhase == 2
                buzzOn = true;
                motorOn = (lvOther == 2);       % vibration stops unless another hazard is at danger
            end

            stat = {'NORMAL','WARNING','DANGER'};
            line3 = sprintf('Tilt %2.0f deg  Max HR %d',tilt,hrMax);
            if manPhase == 1
                line3 = sprintf('Lying still! Buzzer in %2d s',P.manDownTime - S.manDown + 1);
            elseif manPhase == 2
                line3 = 'MAN DOWN - NO MOVEMENT';
            end
            ledText.Value = { ...
                sprintf('HR %3.0f bpm  SpO2 %3.0f%%',hr,spo2), ...
                sprintf('WBGT %4.1fC  Gas %4.0f',wbgt,gas), ...
                line3, ...
                sprintf('STATUS: %s',stat{level+1})};

            % Telegram (needs Wi-Fi). Send on new/higher alert or after cooldown.
            if level == 0
                S.lastSentLevel = 0;
            elseif level > S.lastSentLevel || (S.t - S.lastTG) >= P.tgCooldown
                if wifi
                    addLog(sprintf('[TELEGRAM] %s: %s',stat{level+1},strjoin(reasons,', ')));
                else
                    addLog(sprintf('[TELEGRAM] FAILED (no Wi-Fi). Local alert still active: %s', ...
                           strjoin(reasons,', ')));
                end
                S.lastTG = S.t; S.lastSentLevel = level;
            end

            % MQTT publish (every 5th tick is logged to keep the log readable)
            if wifi && mod(S.t,5) == 0
                pl = struct('hr',round(hr),'spo2',round(spo2),'wbgt',round(wbgt,1), ...
                            'gas',round(gas),'tilt',round(tilt),'level',level);
                addLog(['[MQTT] topic=bitsydb/worker1  ' jsonencode(pl)]);
            end

            loadmA = P.I_awake + wifi*P.I_wifi + motorOn*P.I_motor + buzzOn*P.I_buzzer;
        end

        % ---------- POWER: SOLAR + BATTERY ----------
        loadmA  = loadmA + P.I_rtc;              % RTC is always powered
        solarmA = (P.panelWatt*1000*(sun/1000)*P.chgEff) / 3.7;
        S.batt  = min(P.battCap, max(0, S.batt + (solarmA - loadmA)*P.battDt/3600));
        pct = 100*S.batt/P.battCap;
        S.used = S.used + loadmA*P.battDt/3600;  % cumulative mAh consumed
        S.sleepTicks = S.sleepTicks + asleep;

        % Comparison device: never sleeps, no solar panel (same Wi-Fi/outputs)
        loadB  = P.I_awake + wifi*P.I_wifi + P.I_rtc + motorOn*P.I_motor + buzzOn*P.I_buzzer;
        S.battB = max(0, S.battB - loadB*P.battDt/3600);
        S.usedB = S.usedB + loadB*P.battDt/3600;
        pctB = 100*S.battB/P.battCap;

        if S.batt <= 0
            addLog('[POWER] Battery empty - device OFF'); ledText.Value = {'BATTERY EMPTY'};
        end

        % ---------- BUZZER SOUND + LAMPS ----------
        if buzzOn && buzzerBox.Value && ~isempty(beeper)
            try
                if ~isplaying(beeper), play(beeper); end
            catch
            end
        end
        cols = {[0 0.7 0],[1 0.7 0],[1 0 0]};
        lamp(1).Color = cols{level+1};
        lamp(2).Color = ternary(motorOn,[0.1 0.3 1],[0.6 0.6 0.6]);
        lamp(3).Color = ternary(buzzOn,[1 0 0],[0.6 0.6 0.6]);
        lamp(4).Color = ternary(wifi,[0 0.7 0],[0.6 0.6 0.6]);

        % ---------- UPDATE PLOTS (all sensor values) ----------
        % While the MCU is asleep it does not read the sensors, so those lines show a
        % gap. Movement (IMU wake-up source) and battery are always shown.
        if asleep
            nanList = {'hr','spo2','T','RH','wbgt','gas','tilt'};
            for k = 1:numel(nanList), pushH(nanList{k},NaN); end
        else
            pushH('hr',hr);     pushH('spo2',spo2); pushH('T',T);
            pushH('RH',RH);     pushH('wbgt',wbgt); pushH('gas',gas);
            pushH('tilt',tilt);
        end
        pushH('mot',mot); pushH('batt',pct); pushH('battB',pctB);
        fn = fieldnames(L);
        for k = 1:numel(fn)
            L.(fn{k}).YData = H.(fn{k});
        end
        title(axB,sprintf('Battery %% | solar %+.0f, load %.1f mA',solarmA,loadmA),'FontSize',9);

        % ---------- RTC + BATTERY STATISTICS ----------
        elapsedH = S.t*P.battDt/3600;
        net = loadmA - solarmA;
        if net <= 0, rtA = 'charging'; else, rtA = sprintf('%.1f h',S.batt/net); end
        statsLabel.Text = { ...
            sprintf('RTC  %s',datestr(S.clock,'dd-mmm-yyyy HH:MM:SS')), ...
            sprintf('Elapsed (simulated): %.1f h',elapsedH), ...
            sprintf('PROPOSED  used %6.1f mAh, avg %5.1f mA',S.used,S.used/elapsedH), ...
            sprintf('  asleep %3.0f%%, runtime left: %s',100*S.sleepTicks/S.t,rtA), ...
            sprintf('ALWAYS-ON used %6.1f mAh, avg %5.1f mA',S.usedB,S.usedB/elapsedH), ...
            sprintf('  runtime left %.1f h | saved %.1f mAh',S.battB/loadB,S.usedB-S.used)};
        drawnow limitrate;
    end

    function doFall()
        S.fall = true;
        sld(7).Value = 85; val(7).Text = '85.0';   % lying down
        sld(8).Value = 0;  val(8).Text = '0.0';    % no movement
        addLog('[IMU] Impact > 3 g followed by horizontal posture and no motion');
    end

    function doReset()
        S.fall = false; S.badTilt = 0; S.manDown = 0; S.lastTG = -inf; S.lastSentLevel = 0;
        addLog('Alarms reset by supervisor.');
    end

    function addLog(msg)
        logLines = [{sprintf('[%s]  %s',datestr(S.clock,'HH:MM:SS'),msg)}; logLines];
        if numel(logLines) > 200, logLines = logLines(1:200); end
        logArea.Value = logLines;
    end

    function clearLog()
        logLines = {}; logArea.Value = {''};
    end

    function out = ternary(c,a,b)
        if c, out = a; else, out = b; end
    end

    function closeApp()
        try, stop(tm); delete(tm); catch, end
        try, stop(beeper); catch, end
        delete(fig);
    end
end
