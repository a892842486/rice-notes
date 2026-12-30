static std::wstring PanelFile()
{
    std::wstring s = LookFile();
    return s.substr(0, s.rfind(L'\\')) + L"\\panel.dat";
}
static void SavePanel()
{
    std::ofstream(PanelFile().c_str(), std::ios::binary).write(reinterpret_cast<const char*>(&g_pc), sizeof(g_pc));
}
static void LoadPanel()
{
    PanelCfg c;
    if (std::ifstream(PanelFile().c_str(), std::ios::binary).read(reinterpret_cast<char*>(&c), sizeof(c))) g_pc = c;
    g_pc.size = std::clamp(g_pc.size, 0, 3);
    g_pc.color = std::clamp(g_pc.color, 0, 3);
}
static float PanelSize() { return 18 + g_pc.size * 2.f; }

// null when the note has gone while the panel stayed open
static Note* Writing()
{
    for (auto& n : g_notes)
        if (n.get() == g_write) return g_write;
    return nullptr;
}

// codes: 0-8 theme, 10-13 colour, 20-23 text tone, 30 system font, 31+ fonts, 49 add font,
// 50-52 background, 53 pick picture, 54 wallpaper, 64-67 panel text size, 70 restore defaults,
// 74-77 panel accent, 90-91 side tabs, 92 pin, 93 close, 95-99 sliders, 100+ note card,
// 1000+ trash, 2000 + card * 10 + action, 3000 new note, 3001 empty trash,
// 3010 eye, 3011-3015 sizes, 3020-3023 tidy, 3024 fill, 3025 undo
struct PanelLayout
{
    std::vector<std::pair<D2D1_RECT_F, int>> items;
    std::vector<D2D1_RECT_F> cards;
    std::vector<std::pair<D2D1_RECT_F, std::wstring>> texts;
    float height = 0;
};

static PanelLayout BuildPanel()
{
    PanelLayout p;
    const float size = PanelSize(), rowH = size * 1.5f + 14;
    const float x0 = PanelL + 14, x1 = PanelR - 14;
    float y = 12, top = 0;
    auto add = [&](float l, float t, float r, float b, int code) { p.items.push_back({ D2D1::RectF(l, t, r, b), code }); };
    auto begin = [&] { top = y; y += 14; };
    auto end = [&] { y += 4; p.cards.push_back(D2D1::RectF(PanelL, top, PanelR, y + 10)); y += 22; };
    auto capsule = [&](float right, int first) // 4 cells, right aligned
    {
        float w = size * 2.8f;
        for (int i = 0; i < 4; i++) add(right - (4 - i) * w, y, right - (3 - i) * w, y + 36, first + i);
    };

    if (g_tab == 0)
    {
        begin();
        for (int i = 0; i < 9; i++) add(x0 + i * 74.7f, y, x0 + i * 74.7f + 62, y + 62, i);
        y += 76;
        for (int i = 0; i < 4; i++) add(x0 + i * 30.f, y + 6, x0 + i * 30.f + 24, y + 30, 74 + i);
        capsule(x1 - 3, 64);
        y += 40;
        end();

        begin();
        float bw = size * 6.6f;
        for (int i = 0; i < 3; i++) add(x0 + i * (bw + 10), y, x0 + i * (bw + 10) + bw, y + rowH, 50 + i);
        y += rowH + 12;
        for (int i = 0; i < (g_mode == 2 ? 3 : 2); i++) { add(x0, y, x1, y + 34, 95 + i); y += 38; }
        if (g_mode == 2)
        {
            y += 6;
            add(x0, y, x0 + bw, y + rowH, 53);
            add(x0 + bw + 10, y, x0 + bw * 2 + 10, y + rowH, 54);
            y += rowH;
        }
        end();

        begin();
        p.texts.push_back({ D2D1::RectF(x0, y, x1, y + size * 1.5f), L"字型" });
        y += size * 1.5f + 8;
        int count = static_cast<int>(std::min<size_t>(g_families.size(), 18)) + 2; // system, fonts, add
        float fw = (x1 - x0 - 20) / 3;
        for (int i = 0; i < count; i++)
        {
            float l = x0 + (i % 3) * (fw + 10), t = y + (i / 3) * (rowH + 8);
            add(l, t, l + fw, t + rowH, i == count - 1 ? 49 : 30 + i);
        }
        y += ((count + 2) / 3) * (rowH + 8) - 8;
        end();

        begin(); // taskbar look, codes 24-29 and 14-17
        p.texts.push_back({ D2D1::RectF(x0, y, x1, y + size * 1.5f), L"工作列" });
        y += size * 1.5f + 8;
        for (int i = 0; i < 3; i++)
            add(x0 + i * (x1 - x0 + 6) / 3, y, x0 + (i + 1) * (x1 - x0 + 6) / 3 - 6, y + rowH, 24 + i);
        y += rowH;
        if (g_barLook) // strength, picture behind the bar (14 choose, 15 remove), its height
        {
            y += 6;
            add(x0, y, x1, y + 34, 28);
            y += 40;
            add(x0, y, x1, y + rowH, 14);
            y += rowH;
            if (!g_barPic.px.empty())
            {
                y += 6;
                add(x0, y, x1, y + 34, 29);
                y += 40;
                add(x0, y, x1, y + 34, 17); // picture left to right
                y += 40;
                add(x0, y, x1, y + 34, 16); // picture size
                y += 40;
                add(x0, y, x1, y + rowH, 15);
                y += rowH;
            }
        }
        end();

        add(PanelR - size * 7, y - 8, PanelR, y - 8 + rowH, 70);
        y += rowH;
    }
    else if (g_tab == 2) // time tools: five tiles (80-84), then the hour switch (78)
    {
        begin();
        const float tw = (x1 - x0 - 48) / 5;
        const int order[5] = { 0, 3, 2, 4, 1 }; // clock, stopwatch, countdown, alarm, pomodoro: as in the + menu
        for (int i = 0; i < 5; i++) add(x0 + i * (tw + 12), y, x0 + i * (tw + 12) + tw, y + 122, 80 + order[i]);
        y += 122;
        end();
        if (ToolOn(0)) // the clock's faces go away with the clock
        {
        begin(); // 12/24 sits centred over every clock face: click one to use it
        add((x0 + x1) / 2 - 80, y, (x0 + x1) / 2 + 80, y + rowH, 78);
        y += rowH + 12;
        const float cw = (x1 - x0 - 32) / 5;
        for (int s = 0; s < 15; s++)
            add(x0 + (s % 5) * (cw + 8), y + (s / 5) * 116.f, x0 + (s % 5) * (cw + 8) + cw, y + (s / 5) * 116.f + 108, 6000 + s);
        y += 3 * 116 - 8;
        end();
        }
    }
    else if (g_tab == 3) // system, one titled card per subject: start, windows, taskbar, keys, files
    {
        auto row = [&](int code) { add(x0, y, x1, y + rowH, code); y += rowH; };
        auto title = [&](const wchar_t* name)
        {
            p.texts.push_back({ D2D1::RectF(x0, y, x1, y + size * 1.5f), name });
            y += size * 1.5f + 8;
        };
        begin(); // 68 install / update, 69 uninstall
        title(L"啟動");
        row(85);
        row(62);
        y += 8;
        if (!IsInstalled()) row(68);
        if (!IsInstalled() && HasInstall()) y += 8;
        if (HasInstall()) row(69);
        end();
        begin(); // 86 87 snapping, 89 gap, 19 71 zones
        title(L"排列");
        row(86);
        row(87);
        y += 4;
        add(x0, y, x1, y + 34, 89);
        y += 38;
        row(19);
        if (g_zonesOn) row(71); // which layout
        end();
        begin(); // 88 palette stays on top; 63 switch folds 55-59 45-47 shortcuts and 72 73 picture keys
        row(88);
        y += 12;
        add(x1 - 52, y, x1, y + size * 1.5f, 63); // the switch sits on the title's own line
        title(L"快捷鍵");
        if (g_palOn)
        {
            const int keys[8] = { 58, 55, 56, 57, 59, 45, 46, 47 }; // the palette first; 45-47: shot, text, clipboard
            for (int code : keys) { row(code); y += 8; }
            row(72);
            row(73);
        }
        end();
        begin(); // 18 batch rename in the right-click menu, 60 backup
        title(L"檔案");
        row(18);
        y += 8;
        row(60);
        end();
    }
    else
    {
        // toolbar: show / sizes / tidy, then colours and text tone
        begin();
        add(x0, y, x0 + 32, y + 32, 3010);
        for (int i = 0; i < 5; i++) add(x0 + 48 + i * 32.f, y, x0 + 80 + i * 32.f, y + 32, 3011 + i);
        for (int i = 0; i < 6; i++) add(x1 - (6 - i) * 32.f, y, x1 - (5 - i) * 32.f, y + 32, 3020 + i);
        y += 44;
        for (int i = 0; i < 4; i++) add(x0 + i * 32.f + 2, y + 4, x0 + i * 32.f + 30, y + 32, 10 + i);
        capsule(x1 - 3, 20);
        y += 40;
        end();

        begin();
        add(x0, y, x1, y + 34, 98);
        y += 38;
        add(x0, y, x1, y + 34, 99);
        y += 34;
        end();

        // folders, right above the cards: 8000 all, 8001+ each, 8100 new, 8200 remove the chosen one
        begin();
        {
            float x = x0;
            auto chip = [&](float wide, int code)
            {
                if (x > x0 && x + wide > x1) { x = x0; y += rowH + 8; }
                add(x, y, x + wide, y + rowH, code);
                x += wide + 8;
            };
            chip(size * 3.4f, 8000);
            for (size_t i = 0; i < g_folders.size(); i++)
            {
                size_t n = g_folders[i].name.size();
                if (g_folders[i].id == g_naming) n += g_nameComp.size() + 1;
                chip(std::max(size * 3.4f, size * n + 24), 8001 + static_cast<int>(i));
            }
            if (g_folders.size() < 12) chip(rowH, 8100);
            if (g_folderSel) chip(g_sureFolder ? size * 6 : rowH, 8200);
            y += rowH + 6;
            if (g_folderSel && g_folderMenu == g_folderSel) // 8300-8303 colours, 8304 show / hide
            {
                for (int k = 0; k < 5; k++) add(x0 + k * (rowH + 8), y, x0 + k * (rowH + 8) + rowH, y + rowH, 8300 + k);
                add(x0 + 5 * (rowH + 8), y, x0 + 5 * (rowH + 8) + size * 3.4f, y + rowH, 8305); // original colours
                y += rowH + 6;
            }
            p.texts.push_back({ D2D1::RectF(x0, y, x1, y + size * 1.5f), g_folders.empty() ? L"＋ 新增資料夾"
                : g_folderSel ? L"眼睛、大小、顏色只管這一組・再點名稱可改名" : L"把卡片拖到資料夾分類" });
            y += size * 1.5f;
        }
        end();

        // two columns of cards, four lines each; the last one is "new"
        const float cw = (PanelR - PanelL - 12) / 2, ch = (size - 1) * 1.5f * 4 + 22;
        std::vector<int> shown; // the chosen folder's notes; 0 = the ones not in any folder
        for (size_t n = 0; n < g_notes.size(); n++)
            if (g_notes[n]->folder == g_folderSel) shown.push_back(static_cast<int>(n));
        const int count = static_cast<int>(shown.size());
        for (int k = 0; k <= count; k++)
        {
            float l = PanelL + (k % 2) * (cw + 12), t = y + (k / 2) * (ch + 12);
            if (k == count) { add(l, t, l + cw, t + ch, 3000); break; }
            const int i = shown[k];
            add(l, t, l + cw, t + ch, 100 + i);
            if (i == g_over && !g_dragging)
            {
                const float q = 1 - std::min(1.0f, (GetTickCount64() - g_overAt) / 160.0f);
                add(l + cw - 1 - 30 * (1 - q * q * q), t + 1, l + cw - 1, t + ch - 38, 4000 + i);
            }
            if (i != g_near || g_dragging) continue;
            float row = t + ch - 34;
            const int order[5] = { 7, 4, 6, 0, 5 }; // picture, size, pin, colour, eye
            for (int k = 0; k < 5; k++) add(l + cw - 8 - (5 - k) * 30.f, row, l + cw - 8 - (4 - k) * 30.f, row + 30, 2000 + i * 10 + order[k]);
        }
        y += (count / 2 + 1) * (ch + 12);

        if (TrashCount())
        {
            begin();
            p.texts.push_back({ D2D1::RectF(x0, y, x0 + 120, y + rowH - 6), L"垃圾桶" });
            add(x1 - size * 7, y, x1, y + rowH - 6, 3001);
            y += rowH + 2;
            const float tw = (x1 - x0 - 12) / 3;
            for (int i = 0; i < TrashCount(); i++)
            {
                float l = x0 + (i % 3) * (tw + 6), t = y + (i / 3) * (rowH + 4);
                add(l, t, l + tw, t + rowH - 2, 1000 + i);
                if (g_over == 1000 + i) // the same growing trash strip as on the cards
                {
                    const float q = 1 - std::min(1.0f, (GetTickCount64() - g_overAt) / 160.0f);
                    add(l + tw - 30 * (1 - q * q * q), t + 1, l + tw, t + rowH - 3, 5000 + i);
                }
            }
            y += ((TrashCount() + 2) / 3) * (rowH + 4) - 4;
            end();
        }
    }

    p.height = y;
    const float most = std::max(0.0f, p.height - g_viewH);
    g_scrollTo = std::clamp(g_scrollTo, 0.0f, most);
    if (!g_gliding) g_scroll = std::clamp(g_scroll, 0.0f, most);
    for (auto& i : p.items) { i.first.top -= g_scroll; i.first.bottom -= g_scroll; }
    for (auto& c : p.cards) { c.top -= g_scroll; c.bottom -= g_scroll; }
    for (auto& t : p.texts) { t.first.top -= g_scroll; t.first.bottom -= g_scroll; }

    // the side bar does not scroll
    for (int i = 0; i < 3; i++) add(7, 14 + i * 52.f, 55, 60 + i * 52.f, i == 2 ? 94 : 90 + i);
    add(7, 170, 55, 216, 61);
    add(7, g_viewH - 108, 55, g_viewH - 62, 92); // on top
    add(7, g_viewH - 56, 55, g_viewH - 10, 93);  // close
    return p;
}

