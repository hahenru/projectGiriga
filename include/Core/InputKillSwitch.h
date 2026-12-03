#ifndef GIRIGARA_CORE_INPUT_KILL_SWITCH_H
#define GIRIGARA_CORE_INPUT_KILL_SWITCH_H

// 輸入源頭總開關（設為 true 時，在事件進入 EventBus 前直接攔截丟棄）
struct InputKillSwitch {
    bool disableKeyboard     = false; // 封鎖鍵盤按下/放開事件
    bool disableTextInput    = false; // 封鎖字元/輸入法文字事件
    bool disableMouseMove    = false; // 封鎖滑鼠移動事件
    bool disableMouseButtons = false; // 封鎖滑鼠按鍵點擊事件
    bool disableMouseScroll  = false; // 封鎖滑鼠滾輪事件
    bool disableTouch        = false; // 封鎖觸控螢幕事件（Android / 觸控裝置）
    bool disableGamepad      = false; // 封鎖遊戲手把事件
    bool disableFileDrop     = false; // 封鎖檔案拖放事件

    void setAllMouseDisabled(bool disabled) noexcept {
        disableMouseMove = disabled;
        disableMouseButtons = disabled;
        disableMouseScroll = disabled;
    }

    void setAllDisabled(bool disabled) noexcept {
        disableKeyboard = disabled;
        disableTextInput = disabled;
        disableMouseMove = disabled;
        disableMouseButtons = disabled;
        disableMouseScroll = disabled;
        disableTouch = disabled;
        disableGamepad = disabled;
        disableFileDrop = disabled;
    }
};

#endif // GIRIGARA_CORE_INPUT_KILL_SWITCH_H
