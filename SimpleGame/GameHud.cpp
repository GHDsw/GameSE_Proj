#define NOMINMAX
#include "GameHud.h"

#include <Windows.h>
#include "Dependencies/glew.h"

#include <algorithm>
#include <numeric>
#include <stdexcept>

namespace
{
constexpr auto ink = RGB(21, 29, 31), paper = RGB(31, 41, 42), tile = RGB(39, 51, 51);
constexpr auto edge = RGB(81, 99, 94), text = RGB(233, 231, 215), muted = RGB(178, 188, 178);
constexpr auto jade = RGB(145, 204, 179), gold = RGB(221, 184, 115);
constexpr COLORREF rarityColors[]{RGB(171,184,173), RGB(119,188,160), RGB(153,166,222), RGB(227,183,98)};

enum class ArtSort { Acquired, Name, Rarity, Element };

GLuint Compile(GLenum type, const char* source)
{
    const auto shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint status{};
    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (status == GL_TRUE) return shader;
    glDeleteShader(shader);
    throw std::runtime_error("game HUD shader compilation failed");
}

HFONT Font(int size, int weight, const wchar_t* name = L"맑은 고딕")
{
    return CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE, HANGEUL_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, name);
}

struct Canvas
{
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    void* pixels = nullptr;
    GLuint texture = 0;
    int width = 0, height = 0;
    bool resized = false;

    ~Canvas()
    {
        if (bitmap) { SelectObject(dc, previous); DeleteObject(bitmap); }
        if (dc) DeleteDC(dc);
        if (texture && wglGetCurrentContext()) glDeleteTextures(1, &texture);
    }

    bool Resize(int w, int h)
    {
        if (width == w && height == h) return true;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* next = nullptr;
        const auto image = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &next, nullptr, 0);
        if (!image) return false;
        const auto old = SelectObject(dc, image);
        if (bitmap) DeleteObject(bitmap);
        else previous = old;
        bitmap = image;
        pixels = next;
        width = w;
        height = h;
        resized = true;
        SetBkMode(dc, TRANSPARENT);
        return true;
    }

    void Fill(RECT bounds, COLORREF color) const
    {
        SetDCBrushColor(dc, color);
        FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }

    void Frame(RECT bounds, COLORREF color) const
    {
        SetDCBrushColor(dc, color);
        FrameRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }

    void Label(const std::wstring& label, RECT bounds, HFONT font, COLORREF color, UINT align = DT_LEFT) const
    {
        const auto old = SelectObject(dc, font);
        SetTextColor(dc, color);
        DrawTextW(dc, label.c_str(), -1, &bounds, align | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, old);
    }

    void Upload()
    {
        GdiFlush();
        if (!texture)
        {
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        else glBindTexture(GL_TEXTURE_2D, texture);
        if (resized) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, width, height, 0, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
        else glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
        resized = false;
    }
};

void DrawIcon(const Canvas& out, InventoryIcon icon, int x, int y, COLORREF color)
{
    const auto stroke = [&](int x0, int y0, int x1, int y1)
    {
        MoveToEx(out.dc, x + x0, y + y0, nullptr);
        LineTo(out.dc, x + x1, y + y1);
    };
    SetDCPenColor(out.dc, color);
    const auto old = SelectObject(out.dc, GetStockObject(DC_PEN));
    if (icon == InventoryIcon::Art || icon == InventoryIcon::Technique)
    {
        out.Frame({x + 2, y + 1, x + 20, y + 23}, color);
        stroke(6, 2, 6, 22);
        stroke(10, 7, 17, 7);
        stroke(10, 11, 17, 11);
        stroke(10, 15, 15, 15);
    }
    else if (icon == InventoryIcon::Medicine)
    {
        out.Frame({x + 5, y + 6, x + 18, y + 23}, color);
        stroke(8, 3, 15, 3);
        stroke(11, 10, 11, 19);
        stroke(8, 14, 15, 14);
    }
    else if (icon != InventoryIcon::Empty)
    {
        stroke(4, 21, 20, 3);
        if (icon != InventoryIcon::Staff)
        {
            stroke(9, 14, 18, 3);
            stroke(12, 15, 22, 4);
            if (icon == InventoryIcon::Spear || icon == InventoryIcon::Halberd) stroke(14, 7, 22, 4);
            else stroke(5, 15, 13, 21);
        }
    }
    SelectObject(out.dc, old);
}

std::vector<std::size_t> ArtOrder(const std::vector<InventoryTile>& arts, ArtSort order)
{
    std::vector<std::size_t> indices(arts.size());
    std::iota(indices.begin(), indices.end(), std::size_t{0});
    if (order != ArtSort::Acquired)
        std::stable_sort(indices.begin(), indices.end(), [&](auto a, auto b)
        {
            const auto& first = arts[a];
            const auto& second = arts[b];
            if (order == ArtSort::Rarity) return first.rarity > second.rarity;
            if (order == ArtSort::Element) return first.element < second.element;
            return CompareStringEx(L"ko-KR", 0, first.name.c_str(), -1, second.name.c_str(), -1,
                nullptr, nullptr, 0) == CSTR_LESS_THAN;
        });
    return indices;
}
}

struct GameHud::Impl
{
    Canvas inventory, labels;
    HFONT title = Font(24, FW_BOLD, L"바탕"), sectionFont = Font(16, FW_BOLD), body = Font(14, FW_NORMAL),
        captionFont = Font(12, FW_NORMAL), npcNameFont = Font(20, FW_BOLD);
    GLuint program = 0, vao = 0;
    GLint bounds = -1;
    InventorySection section = InventorySection::Techniques;
    ArtSort order = ArtSort::Acquired;
    std::size_t page = 0;
    std::optional<std::size_t> selection;
    int left = 0, top = 0;
    bool dirty = true;
    enum class HitKind { Content, Tab, Sort, Previous, Next, Command };
    struct Hit { RECT box; HitKind kind; std::size_t index; InventoryCommand command; };
    std::vector<Hit> hits;

    ~Impl()
    {
        if (wglGetCurrentContext()) { glDeleteVertexArrays(1, &vao); if (program) glDeleteProgram(program); }
        for (const auto font : {title, sectionFont, body, captionFont, npcNameFont}) if (font) DeleteObject(font);
    }

    void Initialize()
    {
        constexpr auto vs = R"(#version 330 core
uniform vec4 bounds;
out vec2 uv;
void main(){ uv=vec2(gl_VertexID&1,gl_VertexID>>1); gl_Position=vec4(mix(bounds.xy,bounds.zw,uv),0,1); })";
        constexpr auto fs = R"(#version 330 core
uniform sampler2D content;
in vec2 uv;
out vec4 color;
void main(){ vec3 rgb=texture(content,uv).rgb; if (max(max(rgb.r,rgb.g),rgb.b)==0) discard; color=vec4(rgb,1); })";
        const auto vertex = Compile(GL_VERTEX_SHADER, vs);
        GLuint fragment = 0;
        try { fragment = Compile(GL_FRAGMENT_SHADER, fs); }
        catch (...) { glDeleteShader(vertex); throw; }
        program = glCreateProgram();
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glLinkProgram(program);
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        GLint ready{};
        glGetProgramiv(program, GL_LINK_STATUS, &ready);
        if (ready != GL_TRUE) throw std::runtime_error("game HUD shader link failed");
        bounds = glGetUniformLocation(program, "bounds");
        glGenVertexArrays(1, &vao);
    }

    void Blit(Canvas& canvas, int x, int y, int width, int height, bool repaint = true)
    {
        glDisable(GL_DEPTH_TEST);
        glUseProgram(program);
        if (repaint) canvas.Upload();
        else glBindTexture(GL_TEXTURE_2D, canvas.texture);
        glBindVertexArray(vao);
        glUniform4f(bounds, 2.0f*x/width-1, 1-2.0f*y/height,
            2.0f*(x+canvas.width)/width-1, 1-2.0f*(y+canvas.height)/height);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glUseProgram(0);
        glEnable(GL_DEPTH_TEST);
    }

    void Button(RECT box, const std::wstring& label, HitKind kind, std::size_t value = 0,
        InventoryCommand command = {}, bool chosen = false)
    {
        inventory.Fill(box, chosen ? RGB(52, 76, 68) : tile);
        inventory.Frame(box, chosen ? jade : edge);
        inventory.Label(label, box, body, chosen ? jade : text, DT_CENTER);
        hits.push_back({box, kind, value, command});
    }

    void Card(RECT box, const InventoryTile& item, bool selected)
    {
        inventory.Fill(box, selected ? RGB(49, 73, 65) : tile);
        inventory.Frame(box, selected ? jade : edge);
        const auto accent = rarityColors[std::clamp(item.rarity, 0, 3)];
        inventory.Fill({box.left + 1, box.top + 1, box.left + 3, box.bottom - 1}, accent);
        DrawIcon(inventory, item.icon, box.left + 9, box.top + 8, accent);
        inventory.Label(item.name, {box.left + 37, box.top + 3, box.right - 5, box.top + 27}, body, text);
        inventory.Label(item.detail, {box.left + 8, box.top + 28, box.right - 5, box.bottom - 3}, captionFont, muted);
        if (item.equipped) inventory.Fill({box.right - 6, box.top + 4, box.right - 3, box.top + 8}, jade);
    }
};

GameHud::GameHud() : impl_(std::make_unique<Impl>()) { impl_->Initialize(); }
GameHud::~GameHud() = default;

void GameHud::Open(InventorySection section)
{
    impl_->section = section;
    impl_->page = 0;
    impl_->selection.reset();
    impl_->hits.clear();
    impl_->dirty = true;
}

void GameHud::DrawInventory(const InventoryView& view, int width, int height)
{
    auto& ui = *impl_;
    auto& out = ui.inventory;
    if (width < 340 || height < 330) { ui.hits.clear(); ui.dirty = true; return; }
    const int w = (std::min)(1000, width - 24), h = (std::min)(640, height - 24);
    if (!out.Resize(w, h)) return;
    ui.left = (width - w) / 2;
    ui.top = (height - h) / 2;
    if (!ui.dirty && !out.resized)
    {
        ui.Blit(out, ui.left, ui.top, width, height, false);
        return;
    }
    ui.hits.clear();
    ui.dirty = false;
    out.Fill({0, 0, w, h}, ink);
    out.Frame({0, 0, w, h}, edge);
    out.Fill({1, 1, w - 1, 4}, jade);
    out.Label(L"인벤토리", {20, 9, w-60, 51}, ui.title, text);
    ui.Button({w-52, 12, w-14, 45}, L"닫기", Impl::HitKind::Command, 0, {InventoryAction::Close});

    const int rail = std::clamp(w / 4, 116, 222);
    out.Fill({12, 55, rail, h-13}, paper);
    out.Label(L"플레이어 스탯", {22, 61, rail-5, 87}, ui.sectionFont, jade);
    out.Label(view.realm, {22, 89, rail-5, 109}, ui.body, text);
    out.Label(view.health, {22, 110, rail-5, 130}, ui.body, text);
    out.Label(view.innerPower, {22, 131, rail-5, 151}, ui.body, text);
    out.Label(L"장비 슬롯", {22, 158, rail-5, 184}, ui.sectionFont, jade);
    const int gearHeight = (std::min)(58, (h - 201) / 3);
    for (std::size_t i = 0; i < view.gear.size(); ++i)
    {
        const int y = 186 + static_cast<int>(i) * gearHeight;
        const RECT bounds{21, y, rail-8, y+gearHeight-4};
        auto item = view.gear[i];
        item.name = std::to_wstring(i + 1) + L"  " + item.name;
        ui.Card(bounds, item, view.gearSlot == i);
        ui.hits.push_back({bounds, Impl::HitKind::Command, 0, {InventoryAction::Gear, i}});
    }

    const int x = rail + 12, contentWidth = w - x - 12;
    const int tabWidth = contentWidth / 3;
    constexpr const wchar_t* tabs[]{L"장착 초식", L"획득 무공", L"획득 아이템"};
    for (int i = 0; i < 3; ++i)
        ui.Button({x+i*tabWidth, 55, x+(i+1)*tabWidth-4, 88}, tabs[i], Impl::HitKind::Tab, i, {},
            static_cast<int>(ui.section) == i);

    const auto& entries = ui.section == InventorySection::Techniques ? view.techniques
        : ui.section == InventorySection::Arts ? view.arts : view.items;
    const auto indices = ArtOrder(entries, ui.section == InventorySection::Arts ? ui.order : ArtSort::Acquired);
    int y = 98;
    if (ui.section == InventorySection::Arts)
    {
        constexpr const wchar_t* sorts[]{L"획득순", L"가나다순", L"희귀도순", L"속성순"};
        const int sortWidth = contentWidth / 4;
        for (int i = 0; i < 4; ++i)
            ui.Button({x+i*sortWidth, y, x+(i+1)*sortWidth-3, y+27}, sorts[i], Impl::HitKind::Sort, i, {},
                static_cast<int>(ui.order) == i);
        y += 34;
    }
    const int columns = std::clamp(contentWidth / 155, 1, 4);
    const int cellWidth = contentWidth / columns;
    constexpr int cellHeight = 57;
    const int footer = h - 110;
    const auto perPage = static_cast<std::size_t>(columns * (std::max)(1, (footer - y) / cellHeight));
    const auto pages = (std::max)(std::size_t{1}, (indices.size() + perPage - 1) / perPage);
    ui.page = (std::min)(ui.page, pages - 1);
    const auto first = ui.page * perPage;
    for (std::size_t i = first; i < (std::min)(first + perPage, indices.size()); ++i)
    {
        const auto index = indices[i];
        const int offset = static_cast<int>(i - first);
        const int left = x + (offset % columns) * cellWidth, top = y + (offset / columns) * cellHeight;
        const RECT bounds{left, top, left+cellWidth-5, top+cellHeight-5};
        const bool techniques = ui.section == InventorySection::Techniques;
        ui.Card(bounds, entries[index], techniques ? view.techniqueSlot == index : ui.selection == index);
        ui.hits.push_back({bounds, techniques ? Impl::HitKind::Command : Impl::HitKind::Content, index,
            {InventoryAction::Technique, index}});
    }
    if (entries.empty())
        out.Label(ui.section == InventorySection::Arts ? L"습득한 무공이 없습니다." : L"획득한 아이템이 없습니다.",
            {x+8, y+10, w-20, y+40}, ui.body, muted);

    if (pages > 1)
    {
        const int right = w-13;
        if (ui.page > 0) ui.Button({right-110, footer, right-88, footer+24}, L"‹", Impl::HitKind::Previous);
        out.Label(std::to_wstring(ui.page+1) + L" / " + std::to_wstring(pages),
            {right-85, footer, right-25, footer+24}, ui.captionFont, muted, DT_CENTER);
        if (ui.page+1 < pages) ui.Button({right-22, footer, right, footer+24}, L"›", Impl::HitKind::Next);
    }
    const int actionY = h-52;
    if (ui.section == InventorySection::Techniques)
    {
        out.Label(view.candidatePage + L"  " + view.candidate.name, {x, footer+27, w-16, actionY-2}, ui.body, gold);
        ui.Button({x,actionY,x+26,actionY+29}, L"‹", Impl::HitKind::Command, 0, {InventoryAction::BrowseTechnique, 0, -1});
        ui.Button({x+29,actionY,x+55,actionY+29}, L"›", Impl::HitKind::Command, 0, {InventoryAction::BrowseTechnique, 0, 1});
        ui.Button({x+59,actionY,x+108,actionY+29}, L"등록", Impl::HitKind::Command, 0, {InventoryAction::EquipTechnique});
        ui.Button({x+112,actionY,x+161,actionY+29}, L"해제", Impl::HitKind::Command, 0, {InventoryAction::ClearTechnique});
    }
    else if (ui.selection && *ui.selection < entries.size())
    {
        const auto index = *ui.selection;
        out.Label(entries[index].name + L"  ·  " + entries[index].detail,
            {x, footer+27, w-15, actionY-2}, ui.body, gold);
        const bool arts = ui.section == InventorySection::Arts;
        const auto label = arts ? L"무공 장착" : entries[index].icon == InventoryIcon::Medicine ? L"사용" : L"선택 슬롯에 장착";
        ui.Button({x,actionY,(std::min)(x+141,w-14),actionY+29}, label, Impl::HitKind::Command, 0,
            {arts ? InventoryAction::EquipArt : InventoryAction::UseItem, index});
    }
    out.Label(view.feedback, {x, h-21, w-15, h-5}, ui.captionFont, gold);
    ui.Blit(out, ui.left, ui.top, width, height);
}

InventoryCommand GameHud::Click(int x, int y)
{
    auto& ui = *impl_;
    const POINT local{x-ui.left, y-ui.top};
    for (const auto& hit : ui.hits)
    {
        if (!PtInRect(&hit.box, local)) continue;
        ui.dirty = true;
        switch (hit.kind)
        {
        case Impl::HitKind::Content: ui.selection = hit.index; break;
        case Impl::HitKind::Tab: Open(static_cast<InventorySection>(hit.index)); break;
        case Impl::HitKind::Sort: ui.order = static_cast<ArtSort>(hit.index); ui.page = 0; ui.selection.reset(); break;
        case Impl::HitKind::Previous: if (ui.page) --ui.page; break;
        case Impl::HitKind::Next: ++ui.page; break;
        case Impl::HitKind::Command: return hit.command;
        }
        break;
    }
    return {};
}

void GameHud::DrawNpcLabels(const std::vector<NpcHeadLabel>& labels, int width, int height)
{
    if (labels.empty() || width < 130 || height < 100) return;
    auto& ui = *impl_;
    auto& out = ui.labels;
    std::vector<const NpcHeadLabel*> sorted;
    for (const auto& label : labels) sorted.push_back(&label);
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b)
    {
        if (a->dialogue.empty() != b->dialogue.empty()) return !a->dialogue.empty();
        return a->distance < b->distance;
    });
    struct Plate { const NpcHeadLabel* label; RECT bounds; };
    std::vector<Plate> visible;
    int left = width, top = height, right = 0, bottom = 0;
    constexpr int dialogueHeight = 20, nameHeight = 24, affinityHeight = 15;
    constexpr int barWidth = 48, barHeight = 3, barGap = 2;
    constexpr int labelHeight = nameHeight + affinityHeight + 2 * barHeight + barGap + 2;
    for (const auto* label : sorted)
    {
        const int w = label->dialogue.empty() ? 114 : (std::min)(196, width - 4);
        const int h = labelHeight + (label->dialogue.empty() ? 0 : dialogueHeight);
        if (label->x < 0 || label->x >= width || label->y <= h || label->y >= height) continue;
        const int x = std::clamp(label->x-w/2, 2, width-w-2);
        const RECT box{x, label->y-h, x+w, label->y};
        RECT overlap{};
        if (std::any_of(visible.begin(), visible.end(), [&](const auto& p) { return IntersectRect(&overlap, &p.bounds, &box); })) continue;
        visible.push_back({label, box});
        left = (std::min)(left, x);
        top = (std::min)(top, label->y-h);
        right = (std::max)(right, x+w);
        bottom = (std::max)(bottom, label->y);
    }
    constexpr int alignment = 16;
    left = left / alignment * alignment;
    top = top / alignment * alignment;
    right = (std::min)(width, (right + alignment - 1) / alignment * alignment);
    bottom = (std::min)(height, (bottom + alignment - 1) / alignment * alignment);
    if (visible.empty() || !out.Resize(right-left, bottom-top)) return;
    out.Fill({0, 0, out.width, out.height}, RGB(0,0,0));
    for (const auto& [entry, bounds] : visible)
    {
        const RECT box{bounds.left-left,bounds.top-top,bounds.right-left,bounds.bottom-top};
        const auto drawText = [&](const std::wstring& label, int y, int lineHeight, HFONT font, COLORREF color)
        {
            const RECT line{box.left+2, y, box.right-2, y+lineHeight};
            for (const int offset : {-1, 1})
            {
                RECT shadow = line;
                OffsetRect(&shadow, offset, 1);
                out.Label(label, shadow, font, RGB(19,24,24), DT_CENTER);
            }
            out.Label(label, line, font, color, DT_CENTER);
        };
        int y = box.top;
        if (!entry->dialogue.empty())
        {
            drawText(entry->dialogue, y, dialogueHeight, ui.body, gold);
            y += dialogueHeight;
        }
        drawText(entry->role, y, nameHeight, ui.npcNameFont, text);
        y += nameHeight;
        auto affinity = std::wstring(L"호감도 ");
        if (!entry->affinity) affinity += L"—";
        else affinity += (*entry->affinity > 0 ? L"+" : L"") + std::to_wstring(*entry->affinity);
        drawText(affinity, y, affinityHeight, ui.captionFont, jade);
        y += affinityHeight + 2;
        const int start = (box.left + box.right - barWidth) / 2;
        const auto meter = [&](int value, int maximum, int y, COLORREF color)
        {
            out.Fill({start, y, start+barWidth, y+barHeight}, RGB(46,53,54));
            if (maximum > 0)
                out.Fill({start, y, start+barWidth*std::clamp(value,0,maximum)/maximum, y+barHeight}, color);
        };
        meter(entry->health, entry->maxHealth, y, RGB(216,91,79));
        meter(entry->innerPower, entry->maxInnerPower, y+barHeight+barGap, RGB(79,151,203));
    }
    ui.Blit(out, left, top, width, height);
}
