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

std::vector<std::size_t> ArtOrder(const std::vector<InventoryView::Art>& arts, ArtSort order)
{
    std::vector<std::size_t> indices(arts.size());
    std::iota(indices.begin(), indices.end(), std::size_t{0});
    if (order != ArtSort::Acquired)
        std::stable_sort(indices.begin(), indices.end(), [&](auto a, auto b)
        {
            const auto& first = arts[a].tile;
            const auto& second = arts[b].tile;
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
        captionFont = Font(12, FW_NORMAL);
    GLuint program = 0, vao = 0;
    GLint bounds = -1;
    ArtSort order = ArtSort::Acquired;
    std::size_t artPage = 0, itemPage = 0, movePage = 0;
    std::optional<std::size_t> artSelection, itemSelection, moveSelection;
    bool focusArts = false, revealArt = false;
    int left = 0, top = 0, panelWidth = 0, panelHeight = 0;
    bool dirty = true;
    enum class HitKind { Art, Item, Move, ArtPage, ItemPage, MovePage, CloseArt, Sort, Command };
    struct Hit { RECT box; HitKind kind; std::size_t index; InventoryCommand command; };
    std::vector<Hit> hits;

    ~Impl()
    {
        if (wglGetCurrentContext()) { glDeleteVertexArrays(1, &vao); if (program) glDeleteProgram(program); }
        for (const auto font : {title, sectionFont, body, captionFont}) if (font) DeleteObject(font);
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

    void Blit(Canvas& canvas, int x, int y, int width, int height, bool repaint = true,
        int displayWidth = 0, int displayHeight = 0)
    {
        glDisable(GL_DEPTH_TEST);
        glUseProgram(program);
        if (repaint) canvas.Upload();
        else glBindTexture(GL_TEXTURE_2D, canvas.texture);
        glBindVertexArray(vao);
        const int right = x + (displayWidth > 0 ? displayWidth : canvas.width);
        const int bottom = y + (displayHeight > 0 ? displayHeight : canvas.height);
        glUniform4f(bounds, 2.0f*x/width-1, 1-2.0f*y/height, 2.0f*right/width-1, 1-2.0f*bottom/height);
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
        const bool compact = box.right - box.left < 88 || box.bottom - box.top < 39;
        const int labelLeft = box.left + (compact || item.icon == InventoryIcon::Empty ? 7 : 36);
        if (!compact) DrawIcon(inventory, item.icon, box.left + 9, box.top + 7, accent);
        inventory.Label(item.name, {labelLeft, box.top + 2, box.right - 4, box.top + 25},
            compact ? captionFont : body, text);
        if (box.bottom - box.top >= 36)
            inventory.Label(item.detail, {labelLeft, box.top + 24, box.right - 4, box.bottom - 3}, captionFont, muted);
        if (item.equipped) inventory.Fill({box.right - 6, box.top + 4, box.right - 3, box.top + 8}, jade);
    }

    void ItemCard(RECT box, const InventoryTile& item, bool selected)
    {
        inventory.Fill(box, selected ? RGB(49, 73, 65) : tile);
        inventory.Frame(box, selected ? jade : edge);
        DrawIcon(inventory, item.icon, (box.left + box.right - 24) / 2, box.top + 4, selected ? jade : muted);
        if (box.bottom - box.top >= 40)
            inventory.Label(item.name, {box.left+2, box.bottom-17, box.right-2, box.bottom-2}, captionFont, text, DT_CENTER);
        if (item.equipped) inventory.Fill({box.right-7, box.top+4, box.right-4, box.top+8}, jade);
    }

    void Pager(int right, int y, std::size_t page, std::size_t pages, HitKind kind)
    {
        if (pages <= 1) return;
        if (page > 0) Button({right-90, y, right-68, y+22}, L"‹", kind, page-1);
        inventory.Label(std::to_wstring(page+1) + L" / " + std::to_wstring(pages),
            {right-66, y, right-24, y+22}, captionFont, muted, DT_CENTER);
        if (page+1 < pages) Button({right-22, y, right, y+22}, L"›", kind, page+1);
    }
};

GameHud::GameHud() : impl_(std::make_unique<Impl>()) { impl_->Initialize(); }
GameHud::~GameHud() = default;

void GameHud::Open(bool focusArts)
{
    impl_->focusArts = focusArts;
    impl_->revealArt = false;
    impl_->artPage = impl_->itemPage = impl_->movePage = 0;
    impl_->artSelection.reset();
    impl_->itemSelection.reset();
    impl_->moveSelection.reset();
    impl_->hits.clear();
    impl_->dirty = true;
}

void GameHud::DrawInventory(const InventoryView& view, int width, int height)
{
    auto& ui = *impl_;
    auto& out = ui.inventory;
    if (width < 340 || height < 330) { ui.hits.clear(); ui.dirty = true; return; }
    const int w = std::clamp(width - 24, 560, 1000), h = std::clamp(height - 24, 520, 640);
    if (!out.Resize(w, h)) return;
    const auto scale = (std::min)((width - 24.0) / w, (height - 24.0) / h);
    ui.panelWidth = static_cast<int>(w * (std::min)(scale, 1.0));
    ui.panelHeight = static_cast<int>(h * (std::min)(scale, 1.0));
    ui.left = (width - ui.panelWidth) / 2;
    ui.top = (height - ui.panelHeight) / 2;
    if (!ui.dirty && !out.resized)
    {
        ui.Blit(out, ui.left, ui.top, width, height, false, ui.panelWidth, ui.panelHeight);
        return;
    }
    ui.hits.clear();
    ui.dirty = false;
    out.Fill({0, 0, w, h}, ink);
    out.Frame({0, 0, w, h}, edge);
    out.Fill({1, 1, w - 1, 4}, jade);
    out.Label(L"인벤토리", {20, 9, w-60, 51}, ui.title, text);
    ui.Button({w-52, 12, w-14, 45}, L"닫기", Impl::HitKind::Command, 0, {InventoryAction::Close});

    const int rail = std::clamp(w / 4, 116, 236);
    out.Fill({12, 55, rail, h-13}, paper);
    constexpr int statTop = 87, statHeight = 20;
    out.Label(L"플레이어 스탯", {22, 56, rail-5, statTop}, ui.sectionFont, jade);
    const std::wstring* stats[]{&view.realm, &view.health, &view.innerPower};
    for (int i = 0; i < 3; ++i)
        out.Label(*stats[i], {22, statTop+i*statHeight, rail-5, statTop+(i+1)*statHeight}, ui.body, text);
    constexpr int gearTop = statTop + 3 * statHeight + 23, gearHeight = 49;
    out.Label(L"장비 슬롯", {22, gearTop-21, rail-5, gearTop}, ui.sectionFont, jade);
    for (std::size_t i = 0; i < view.gear.size(); ++i)
    {
        const int y = gearTop + static_cast<int>(i) * gearHeight;
        const RECT bounds{21, y, rail-8, y+gearHeight-4};
        auto item = view.gear[i];
        item.name = std::to_wstring(i + 1) + L"  " + item.name;
        ui.Card(bounds, item, view.gearSlot == i);
        ui.hits.push_back({bounds, Impl::HitKind::Command, 0, {InventoryAction::Gear, i}});
    }
    const int itemHead = gearTop + 3 * gearHeight + 6, itemTop = itemHead + 27;
    const int itemWidth = rail - 29, itemColumns = std::clamp(itemWidth / 48, 2, 4);
    const int itemCellWidth = itemWidth / itemColumns, itemCellHeight = 55;
    const int itemRows = (std::max)(1, (h - 90 - itemTop) / itemCellHeight);
    const auto itemsPerPage = static_cast<std::size_t>(itemColumns * itemRows);
    const auto itemPages = (std::max)(std::size_t{1}, (view.items.size()+itemsPerPage-1) / itemsPerPage);
    ui.itemPage = (std::min)(ui.itemPage, itemPages-1);
    out.Label(L"아이템", {22,itemHead,rail-8,itemHead+22}, ui.sectionFont, jade);
    const auto firstItem = ui.itemPage * itemsPerPage;
    for (auto i = firstItem; i < (std::min)(firstItem+itemsPerPage, view.items.size()); ++i)
    {
        const int offset = static_cast<int>(i - firstItem);
        const int x = 21+(offset%itemColumns)*itemCellWidth, y = itemTop+(offset/itemColumns)*itemCellHeight;
        const RECT box{x,y,x+itemCellWidth-3,y+itemCellHeight-4};
        ui.ItemCard(box, view.items[i], ui.itemSelection == i);
        ui.hits.push_back({box, Impl::HitKind::Item, i, {}});
    }
    if (view.items.empty()) out.Label(L"보유 아이템 없음", {22,itemTop,rail-7,itemTop+24}, ui.captionFont, muted);
    ui.Pager(rail-8, h-88, ui.itemPage, itemPages, Impl::HitKind::ItemPage);
    if (ui.itemSelection && *ui.itemSelection < view.items.size())
    {
        const auto index = *ui.itemSelection;
        const auto& item = view.items[index];
        out.Label(item.name + L" · " + item.detail, {22,h-64,rail-8,h-45}, ui.captionFont, gold);
        ui.Button({21,h-43,rail-8,h-17}, item.icon == InventoryIcon::Medicine ? L"사용" : L"장비 장착",
            Impl::HitKind::Command, 0, {InventoryAction::UseItem, index});
    }

    const int left = rail + 12, right = w - 13, contentWidth = right - left;
    out.Label(L"장착 초식", {left,55,right,80}, ui.sectionFont, jade);
    const int slotHeight = std::clamp((h - 242)/3, 29, 49), slotWidth = contentWidth/4;
    constexpr int slotTop = 81, slotsPerRow = 4;
    const int slotCount = static_cast<int>(view.techniques.size());
    for (int i = 0; i < slotCount; ++i)
    {
        const int x = left+(i%slotsPerRow)*slotWidth, y = slotTop+(i/slotsPerRow)*slotHeight;
        const RECT box{x,y,x+slotWidth-4,y+slotHeight-4};
        const auto index = static_cast<std::size_t>(i);
        ui.Card(box, view.techniques[index], view.techniqueSlot == index);
        ui.hits.push_back({box, Impl::HitKind::Command, 0, {InventoryAction::Technique, index}});
    }
    const int actionY = slotTop + ((slotCount+slotsPerRow-1)/slotsPerRow)*slotHeight;
    if (!view.candidatePage.empty())
    {
        ui.Button({left,actionY,left+23,actionY+24}, L"‹", Impl::HitKind::Command, 0, {InventoryAction::BrowseTechnique, 0, -1});
        ui.Button({left+26,actionY,left+49,actionY+24}, L"›", Impl::HitKind::Command, 0, {InventoryAction::BrowseTechnique, 0, 1});
        out.Label(view.candidatePage + L"  " + view.candidate.name, {left+56,actionY,right-94,actionY+24}, ui.captionFont, gold);
        ui.Button({right-89,actionY,right-46,actionY+24}, L"등록", Impl::HitKind::Command, 0, {InventoryAction::EquipTechnique});
        ui.Button({right-43,actionY,right,actionY+24}, L"해제", Impl::HitKind::Command, 0, {InventoryAction::ClearTechnique});
    }

    const auto indices = ArtOrder(view.arts, ui.order);
    if (ui.focusArts && !indices.empty()) ui.artSelection = indices.front();
    ui.focusArts = false;
    const bool detailsOpen = ui.artSelection && *ui.artSelection < view.arts.size();
    const int artHead = actionY + 35, sortY = artHead+26, artTop = sortY+29, artBottom = h-26;
    const int sortWidth = contentWidth / 4;
    out.Fill({left, artHead-4, right, artHead-3}, edge);
    out.Label(L"획득 무공", {left,artHead,right,sortY}, ui.sectionFont, jade);
    constexpr const wchar_t* sorts[]{L"획득순", L"가나다순", L"희귀도순", L"속성순"};
    for (int i = 0; i < 4; ++i)
        ui.Button({left+i*sortWidth,sortY,left+(i+1)*sortWidth-3,sortY+23}, sorts[i], Impl::HitKind::Sort, i, {},
            static_cast<int>(ui.order) == i);

    const int artWidth = detailsOpen ? std::clamp(contentWidth/3, 73, 208) : contentWidth;
    const int artColumns = detailsOpen ? 1 : std::clamp(artWidth/120, 1, 4);
    const int artCellWidth = artWidth/artColumns, artCellHeight = 52;
    const auto artsPerPage = static_cast<std::size_t>(artColumns * (std::max)(1, (artBottom-artTop)/artCellHeight));
    const auto artPages = (std::max)(std::size_t{1}, (indices.size()+artsPerPage-1)/artsPerPage);
    ui.artPage = (std::min)(ui.artPage, artPages-1);
    if (detailsOpen)
    {
        const auto selected = std::find(indices.begin(), indices.end(), *ui.artSelection);
        if (selected != indices.end() && ui.revealArt)
            ui.artPage = static_cast<std::size_t>(selected-indices.begin())/artsPerPage;
    }
    ui.revealArt = false;
    ui.Pager(right, artHead+1, ui.artPage, artPages, Impl::HitKind::ArtPage);
    const auto firstArt = ui.artPage*artsPerPage;
    for (auto i = firstArt; i < (std::min)(firstArt+artsPerPage, indices.size()); ++i)
    {
        const auto index = indices[i];
        const int offset = static_cast<int>(i-firstArt);
        const int x = left+(offset%artColumns)*artCellWidth, y = artTop+(offset/artColumns)*artCellHeight;
        const RECT box{x,y,x+artCellWidth-4,y+artCellHeight-4};
        ui.Card(box, view.arts[index].tile, ui.artSelection == index);
        ui.hits.push_back({box, Impl::HitKind::Art, index, {}});
    }
    if (indices.empty()) out.Label(L"습득한 무공이 없습니다.", {left+6,artTop,right,artTop+28}, ui.body, muted);

    if (detailsOpen)
    {
        const auto index = *ui.artSelection;
        const auto& art = view.arts[index];
        const int x = left+artWidth+7;
        out.Fill({x,artTop,right,artBottom}, paper);
        out.Frame({x,artTop,right,artBottom}, edge);
        out.Label(art.tile.name, {x+10,artTop+3,right-39,artTop+27}, ui.sectionFont,
            art.tile.rarity < 0 ? text : rarityColors[std::clamp(art.tile.rarity,0,3)]);
        ui.Button({right-33,artTop+4,right-5,artTop+25}, L"‹", Impl::HitKind::CloseArt);
        out.Label(art.tile.detail, {x+10,artTop+27,right-8,artTop+46}, ui.captionFont, muted);
        const int movesTop = artTop+54, buttonY = artBottom-31;
        if (movesTop+18 < buttonY)
        {
            out.Label(L"초식", {x+10,movesTop,right-8,movesTop+20}, ui.sectionFont, jade);
            constexpr int moveHeight = 26;
            const auto movesPerPage = static_cast<std::size_t>((std::max)(1, (buttonY-movesTop-24)/moveHeight));
            const auto movePages = (std::max)(std::size_t{1}, (art.moves.size()+movesPerPage-1)/movesPerPage);
            ui.movePage = (std::min)(ui.movePage, movePages-1);
            ui.Pager(right-8, movesTop, ui.movePage, movePages, Impl::HitKind::MovePage);
            const auto firstMove = ui.movePage*movesPerPage;
            for (auto i = firstMove; i < (std::min)(firstMove+movesPerPage, art.moves.size()); ++i)
            {
                const int row = movesTop + 23 + static_cast<int>(i-firstMove)*moveHeight;
                const RECT bounds{x+8,row,right-8,(std::min)(row+23,buttonY-1)};
                const bool selected = ui.moveSelection == i;
                out.Fill(bounds, selected ? RGB(49, 73, 65) : tile);
                if (selected) out.Frame(bounds, jade);
                out.Label(std::to_wstring(i+1) + L"초식", {x+13,row,x+62,row+23}, ui.captionFont, gold);
                out.Label(art.moves[i], {x+65,row,right-13,row+23}, ui.body, text);
                if (art.usesTechniqueSlots) ui.hits.push_back({bounds, Impl::HitKind::Move, i, {}});
            }
        }
        if (buttonY >= artTop+47)
        {
            const RECT button{x+8,buttonY,right-8,artBottom-6};
            if (!art.usesTechniqueSlots)
                ui.Button(button, art.tile.equipped ? L"장착 중 · 4 사용" : L"무공 장착",
                    Impl::HitKind::Command, 0, {InventoryAction::EquipArt, index}, art.tile.equipped);
            else if (!art.compatibleWeapon)
                out.Label(L"무공에 맞는 무기를 장착하세요", button, ui.captionFont, muted, DT_CENTER);
            else if (!ui.moveSelection)
                out.Label(L"장착할 초식을 선택하세요", button, ui.captionFont, muted, DT_CENTER);
            else
            {
                const auto slot = view.techniqueSlot;
                const std::wstring label = slot < view.techniques.size() && !view.techniques[slot].name.empty()
                    ? std::wstring(1, view.techniques[slot].name.front()) + L" 슬롯에 등록" : L"선택 슬롯에 등록";
                ui.Button(button, label, Impl::HitKind::Command, 0, {InventoryAction::EquipArtMove, index, 0, *ui.moveSelection});
            }
        }
    }
    out.Label(view.feedback, {left,h-22,right,h-5}, ui.captionFont, gold);
    ui.Blit(out, ui.left, ui.top, width, height, true, ui.panelWidth, ui.panelHeight);
}

InventoryCommand GameHud::Click(int x, int y)
{
    auto& ui = *impl_;
    if (ui.hits.empty() || x < ui.left || y < ui.top || x >= ui.left+ui.panelWidth || y >= ui.top+ui.panelHeight)
        return {};
    const POINT local{(x-ui.left)*ui.inventory.width/ui.panelWidth, (y-ui.top)*ui.inventory.height/ui.panelHeight};
    for (const auto& hit : ui.hits)
    {
        if (!PtInRect(&hit.box, local)) continue;
        ui.dirty = true;
        switch (hit.kind)
        {
        case Impl::HitKind::Art: ui.artSelection = hit.index; ui.revealArt = true; ui.movePage = 0; ui.moveSelection.reset(); break;
        case Impl::HitKind::Item: ui.itemSelection = hit.index; break;
        case Impl::HitKind::Move: ui.moveSelection = hit.index; break;
        case Impl::HitKind::ArtPage: ui.artPage = hit.index; break;
        case Impl::HitKind::ItemPage: ui.itemPage = hit.index; break;
        case Impl::HitKind::MovePage: ui.movePage = hit.index; break;
        case Impl::HitKind::CloseArt: ui.artSelection.reset(); ui.artPage = 0; break;
        case Impl::HitKind::Sort: ui.order = static_cast<ArtSort>(hit.index); ui.artPage = 0; ui.artSelection.reset(); break;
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
    constexpr int dialogueHeight = 20, nameHeight = 16, affinityHeight = 15;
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
        drawText(entry->role, y, nameHeight, ui.body, text);
        y += nameHeight;
        auto affinity = std::wstring(L"♥ ");
        if (!entry->affinity) affinity += L"—";
        else affinity += (*entry->affinity > 0 ? L"+" : L"") + std::to_wstring(*entry->affinity);
        drawText(affinity, y, affinityHeight, ui.captionFont, RGB(246, 156, 162));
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
