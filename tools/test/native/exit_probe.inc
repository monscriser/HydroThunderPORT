    if (std::getenv("HT_BOOT_TEST") && std::getenv("HT_EXIT_CHECK")) {
      std::thread([this] {
        using Key = rex::ui::VirtualKey;
        const auto send = [this](int delay, Key key, bool alt, bool repeat) {
          std::this_thread::sleep_for(std::chrono::milliseconds(delay));
          app_context().CallInUIThreadDeferred([this,key,alt,repeat] {
            auto state = [&] {
              return window()->GetCursorVisibility() == rex::ui::Window::CursorVisibility::kAutoHidden;
            };
            REXLOG_WARN("[exit-check] key={} alt={} repeat={} panel={} auto={}",
                        int(key), alt, repeat, HtSettingsPanelOpen(), state());
            rex::ui::KeyEvent event(window(),key,1,repeat,false,false,alt,false);
            OnKeyDown(event);
            REXLOG_WARN("[exit-check] returned handled={} panel={} auto={}",
                        event.is_handled(), HtSettingsPanelOpen(), state());
          });
        };
        send(8000, Key::kF1, false, false);
        send(4000, Key::kF5, false, false);
        send(2000, Key::kF4, false, false);
        send(3000, Key::kF4, false, false);
        send(1000, Key::kF4, true, true);
        send(2000, Key::kF4, true, false);
        std::this_thread::sleep_for(std::chrono::seconds(4));
        app_context().CallInUIThreadDeferred([this] {
          REXLOG_WARN("[exit-check] fallback");
          window()->RequestClose();
        });
      }).detach();
    }
