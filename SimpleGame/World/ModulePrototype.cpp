#include "stdafx.h"
#include "ModulePrototype.h"
#include "TerrainPresentation.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <sstream>

namespace wuxia
{
namespace
{
constexpr float depthRange = 4096;
constexpr double pi = 3.14159265358979323846;
struct Vertex { Point point; double height; };
using Face = std::array<Vertex, 4>;
using RenderTint = ActorColor;
RenderTint Shade(RenderTint color, float light)
{ return {color.red * light, color.green * light, color.blue * light, color.alpha}; }

template<class Draw>
void Plate(Rect rect, double height, RenderTint color, Draw draw)
{
    draw({{{{rect.left, rect.bottom}, height}, {{rect.right, rect.bottom}, height},
        {{rect.right, rect.top}, height}, {{rect.left, rect.top}, height}}}, color);
}

template<class Draw>
void Wall(Point a, Point b, double lowA, double lowB, double highA, double highB, RenderTint color, Draw draw)
{ draw({{{a, lowA}, {b, lowB}, {b, highB}, {a, highA}}}, color); }

template<class Draw>
void Box(Rect rect, double low, double high, RenderTint color, Draw draw)
{
    const Point a{rect.left, rect.bottom}, b{rect.right, rect.bottom}, c{rect.right, rect.top}, d{rect.left, rect.top};
    Wall(a, b, low, low, high, high, Shade(color, 0.74f), draw);
    Wall(b, c, low, low, high, high, Shade(color, 0.64f), draw);
    Wall(c, d, low, low, high, high, Shade(color, 0.74f), draw);
    Wall(d, a, low, low, high, high, Shade(color, 0.64f), draw);
    Plate(rect, high, color, draw);
}

Renderer::SurfaceVertex ToWorldVertex(Vertex v, RenderTint color)
{
    const auto x = static_cast<float>(v.point.x), y = static_cast<float>(v.point.y), h = static_cast<float>(v.height);
    return {world::ProjectElevated(x, y, h, 1), world::TerrainViewDepth(x, y, h),
        color.red, color.green, color.blue, color.alpha};
}

void DrawFace(Renderer& renderer, const Face& face, RenderTint color, const world::CameraView& camera, double height)
{
    const double x0 = camera.position.x + static_cast<double>(camera.offset.x);
    const double y0 = camera.position.z + static_cast<double>(camera.offset.z);
    std::array<Renderer::SurfaceVertex, 4> vertices{};
    for (std::size_t i = 0; i < face.size(); ++i)
    {
        const float x = static_cast<float>(face[i].point.x - x0), y = static_cast<float>(face[i].point.y - y0);
        const float h = static_cast<float>(face[i].height - height);
        vertices[i] = {world::ProjectElevated(x, y, h, camera.pixelsPerMeter),
            0.5f + world::TerrainViewDepth(x, y, h) / depthRange, color.red, color.green, color.blue, color.alpha};
    }
    renderer.DrawSurfaceQuad(vertices);
}
}

ModulePrototype::ModulePrototype(std::uint64_t seed) : Actor({}, 0, {}) { Regenerate(seed); }

void ModulePrototype::Regenerate(std::uint64_t seed)
{
    map_ = ModuleMap::Generate({}, seed);
    seed_ = seed;
    const auto center = map_.Center(map_.Start());
    player_ = {center.x - 6, center.y};
    enemy_ = {center.x + 6, center.y};
    facing_ = {1, 0};
    strikeTimer_ = 0;
    enemyHealth_ = 3;
    BuildGeometry();
    const auto highest = std::max_element(map_.Modules().begin(), map_.Modules().end(),
        [](const auto& a, const auto& b) { return a.heightLevel < b.heightLevel; });
    std::cout << "모듈 맵 생성 | 시드 " << seed_ << " | 모듈 " << map_.Modules().size()
        << "개 | 최고 고도 " << map_.Level(static_cast<std::size_t>(highest - map_.Modules().begin())) << "m\n";
}

void ModulePrototype::BuildGeometry()
{
    auto surface = std::make_unique<Renderer::RetainedSurface>();
    const auto draw = [&](const Face& face, RenderTint color)
    {
        for (const int i : {0, 1, 2, 0, 2, 3}) surface->vertices.push_back(ToWorldVertex(face[i], color));
    };
    const auto portalPoint = [&](std::size_t cell, int d, double inward, double along)
    {
        auto p = map_.Edge(cell, d, inward);
        p.x += directionY[d] * along; p.y -= directionX[d] * along;
        return p;
    };
    for (std::size_t cell = 0; cell < map_.Modules().size(); ++cell)
    {
        const auto& instance = map_.Modules()[cell];
        const auto& model = ModuleMap::Template(instance.templateId);
        const auto center = map_.Center(cell);
        const auto level = map_.Level(cell);
        const auto warmth = static_cast<float>(level / (level + 6));
        RenderTint ground{0.38f + 0.35f * warmth, 0.49f + 0.04f * warmth, 0.35f - 0.09f * warmth, 1};
        if (model.visualStyle) ground = Shade(ground, 0.90f);
        constexpr double rampStart = moduleSize * 0.5 - rampDepth;
        constexpr std::array cuts{-16.0, -rampStart, -portalHalfWidth, portalHalfWidth, rampStart, 16.0};
        const auto arena = map_.Placed(cell, model.arena);
        for (std::size_t x = 1; x < cuts.size(); ++x)
            for (std::size_t y = 1; y < cuts.size(); ++y)
            {
                const Rect r{center.x + cuts[x - 1], center.y + cuts[y - 1], center.x + cuts[x], center.y + cuts[y]};
                // Ramp rectangles occupy the same footprint as their collision surface.
                bool ramp = false;
                const Point mid{(r.left + r.right) / 2, (r.bottom + r.top) / 2};
                for (int d = 0; d < 4; ++d)
                {
                    if (map_.Seam(cell, d) != SeamKind::Ramp) continue;
                    const double along = (mid.x - center.x) * directionY[d] - (mid.y - center.y) * directionX[d];
                    const double inward = 16 - (mid.x - center.x) * directionX[d] - (mid.y - center.y) * directionY[d];
                    ramp |= std::abs(along) < portalHalfWidth && inward < rampDepth;
                }
                const bool inArena = mid.x > arena.left && mid.x < arena.right && mid.y > arena.bottom && mid.y < arena.top;
                if (!ramp) Plate(r, level, Shade(ground, inArena ? 1.10f : 1.0f), draw);
            }
        constexpr RenderTint border{0.47f, 0.43f, 0.33f, 1}, rampColor{0.72f, 0.65f, 0.46f, 1};
        for (int d = 0; d < 4; ++d)
        {
            const auto barrier = [&](double left, double right)
            {
                const auto a = portalPoint(cell, d, 0, left), b = portalPoint(cell, d, 0, right);
                const auto c = portalPoint(cell, d, boundaryWallThickness, left);
                const auto e = portalPoint(cell, d, boundaryWallThickness, right);
                const Rect top{(std::min)({a.x,b.x,c.x,e.x}), (std::min)({a.y,b.y,c.y,e.y}),
                    (std::max)({a.x,b.x,c.x,e.x}), (std::max)({a.y,b.y,c.y,e.y})};
                Box(top, -1.2, level + 0.5, border, draw);
            };
            const auto seamKind = map_.Seam(cell, d);
            if (seamKind == SeamKind::Flat) continue;
            if (seamKind == SeamKind::Closed) { barrier(-16, 16); continue; }
            barrier(-16, -portalHalfWidth); barrier(portalHalfWidth, 16);
            const double other = map_.Level(*map_.Neighbor(cell, d));
            const double seam = (level + other) * 0.5;
            const Point a = portalPoint(cell, d, rampDepth, -portalHalfWidth);
            const Point b = portalPoint(cell, d, rampDepth, portalHalfWidth);
            const Point c = portalPoint(cell, d, 0, portalHalfWidth);
            const Point e = portalPoint(cell, d, 0, -portalHalfWidth);
            draw({{{a, level}, {b, level}, {c, seam}, {e, seam}}}, rampColor);
            const auto side = Shade(rampColor, 0.68f);
            Wall(a, e, level, (std::min)(seam, level), level + 0.13, (std::max)(seam, level) + 0.13, side, draw);
            Wall(b, c, level, (std::min)(seam, level), level + 0.13, (std::max)(seam, level) + 0.13, side, draw);
            for (int stripe = 1; stripe < 5; ++stripe)
            {
                const double near = rampDepth * stripe / 5;
                const double far = near + rampDepth * 0.02;
                const auto h = [&](double inward) { return seam + (level - seam) * inward / rampDepth + 0.025; };
                draw({{{portalPoint(cell,d,near,-2.8),h(near)}, {portalPoint(cell,d,near,2.8),h(near)},
                    {portalPoint(cell,d,far,2.8),h(far)}, {portalPoint(cell,d,far,-2.8),h(far)}}},
                    Shade(rampColor, 0.76f));
            }
        }
        for (const auto obstacle : model.obstacles)
        {
            const auto shape = map_.Placed(cell, obstacle);
            const double height = 1.6 + (instance.decorationSeed % 5) * 0.20;
            constexpr RenderTint rock{0.56f, 0.57f, 0.55f, 1}, wood{0.53f, 0.34f, 0.21f, 1};
            Box(shape, level, level + height, model.visualStyle ? wood : rock, draw);
        }
    }
    const auto terrainCount = static_cast<GLsizei>(surface->vertices.size());
    for (std::size_t cell = 0; cell < map_.Modules().size(); ++cell)
    {
        const auto& instance = map_.Modules()[cell];
        const auto& model = ModuleMap::Template(instance.templateId);
        const auto level = map_.Level(cell);
        const auto floor = map_.Placed(cell, model.floor);
        constexpr RenderTint line{0.34f, 0.88f, 1, 0.82f};
        Plate({floor.left, floor.bottom, floor.right, floor.bottom + 0.15}, level + 0.03, line, draw);
        Plate({floor.left, floor.top - 0.15, floor.right, floor.top}, level + 0.03, line, draw);
        Plate({floor.left, floor.bottom, floor.left + 0.15, floor.top}, level + 0.03, line, draw);
        Plate({floor.right - 0.15, floor.bottom, floor.right, floor.top}, level + 0.03, line, draw);
        Plate(map_.Placed(cell, model.arena), level + 0.04, {0.29f, 0.91f, 0.74f, 0.30f}, draw);
        for (const auto obstacle : model.obstacles)
            Plate(map_.Placed(cell, obstacle), level + 3.0, {1, 0.42f, 0.31f, 0.40f}, draw);
        for (int d = 0; d < 4; ++d)
        {
            if (map_.Seam(cell, d) != SeamKind::Ramp) continue;
            const auto p = map_.Edge(cell, d, 1);
            const auto ground = map_.Sample(p);
            Plate({p.x - 0.65, p.y - 0.65, p.x + 0.65, p.y + 0.65}, ground->elevation + 0.16,
                {0.99f, 0.87f, 0.45f, 0.95f}, draw);
        }
    }
    terrainCounts_ = {terrainCount};
    debugStarts_ = {terrainCount};
    debugCounts_ = {static_cast<GLsizei>(surface->vertices.size()) - terrainCount};
    surface_ = std::move(surface);
}

double ModulePrototype::PlayerHeight() const { return map_.Sample(player_)->elevation; }

void ModulePrototype::Tick(double seconds, world::MovementInput input)
{
    seconds = std::clamp(seconds, 0.0, 0.05);
    if (editingSeed_) return;
    const float x = static_cast<float>(input.right) - input.left, y = static_cast<float>(input.forward) - input.backward;
    const auto length = std::hypot(x, y);
    if (length > 0)
    {
        const auto step = world::UnprojectGround({x / length, y / length}, 1);
        const double magnitude = std::hypot(step.x, step.z);
        facing_ = {step.x / magnitude, step.z / magnitude};
        const double distance = seconds * (input.running ? 9.0 : 5.0);
        player_ = map_.Move(player_, {facing_.x * distance, facing_.y * distance});
    }
    strikeTimer_ = (std::max)(0.0, strikeTimer_ - seconds);
    MoveEnemy(seconds);
}

void ModulePrototype::MoveEnemy(double seconds)
{
    if (enemyHealth_ <= 0) return;
    const auto playerGround = map_.Sample(player_);
    const auto enemyGround = map_.Sample(enemy_);
    if (playerGround->module != enemyGround->module || playerGround->ramp >= 0) return;
    const auto& module = map_.Modules()[enemyGround->module];
    const auto arena = map_.Placed(enemyGround->module, ModuleMap::Template(module.templateId).arena);
    if (player_.x < arena.left || player_.x > arena.right || player_.y < arena.bottom || player_.y > arena.top) return;
    const Point delta{player_.x - enemy_.x, player_.y - enemy_.y};
    const auto length = std::hypot(delta.x, delta.y);
    if (length <= 2.2) return;
    const double step = (std::min)(seconds * 2.1, length - 2.2) / length;
    enemy_ = map_.Move(enemy_, {delta.x * step, delta.y * step});
}

void ModulePrototype::Attack(Strike kind)
{
    strike_ = kind; strikeOrigin_ = player_; strikeFacing_ = facing_;
    strikeHeight_ = PlayerHeight(); strikeTimer_ = 0.45;
    const auto enemyGround = map_.Sample(enemy_);
    if (enemyHealth_ > 0 && std::abs(enemyGround->elevation - strikeHeight_) < 0.25
        && map_.Sample(player_)->module == enemyGround->module && StrikeContains(kind, player_, facing_, enemy_))
    {
        --enemyHealth_;
        std::cout << "공격 명중 | 적 체력 " << enemyHealth_ << "/3\n";
    }
}

void ModulePrototype::CancelSeedEdit() { editingSeed_ = false; seedInput_.clear(); }
void ModulePrototype::Key(unsigned char key)
{
    if (editingSeed_)
    {
        if (key >= '0' && key <= '9' && seedInput_.size() < 20) seedInput_ += static_cast<char>(key);
        else if (key == '\b' && !seedInput_.empty()) seedInput_.pop_back();
        else if (key == '\r' || key == '\n')
        {
            std::uint64_t seed = 0;
            const auto result = std::from_chars(seedInput_.data(), seedInput_.data() + seedInput_.size(), seed);
            if (result.ec != std::errc{}) { std::cout << "올바른 정수 시드를 입력하세요.\n"; return; }
            CancelSeedEdit();
            Regenerate(seed);
        }
        return;
    }
    switch (key)
    {
    case 'i': case 'I': editingSeed_ = true; break;
    case 'r': case 'R': Regenerate(seed_); break;
    case 'n': case 'N': Regenerate(seed_ + 1); break;
    case '1': Attack(Strike::Slash); break;
    case '2': Attack(Strike::Pierce); break;
    case '3': Attack(Strike::Hit); break;
    case ' ': player_ = map_.Move(player_, {facing_.x * 3, facing_.y * 3}); break;
    case 'f': case 'F': player_ = map_.Move(player_, {facing_.x * 6, facing_.y * 6}); break;
    }
}

void ModulePrototype::ToggleDebug() { debug_ = !debug_; }

void ModulePrototype::Follow(world::CameraView& camera) const
{
    camera.position = {static_cast<std::int64_t>(std::floor(player_.x)), static_cast<std::int64_t>(std::floor(player_.y))};
    camera.offset = {static_cast<float>(player_.x - camera.position.x), static_cast<float>(player_.y - camera.position.z)};
}

std::wstring ModulePrototype::Title(double fps) const
{
    const auto ground = map_.Sample(player_);
    const auto& module = map_.Modules()[ground->module];
    std::wostringstream title;
    title << L"모듈 강호 | 시드 " << seed_;
    if (editingSeed_) title << L" | 시드 입력 " << std::wstring(seedInput_.begin(), seedInput_.end()) << L" (Enter 적용)";
    else
    {
        title.precision(1);
        title << std::fixed << L" | XY " << player_.x << L',' << player_.y << L" | Z " << ground->elevation
            << L"m | 층 " << module.heightLevel << (ground->ramp >= 0 ? L" | 경사로" : L"");
        if (debug_)
        {
            title << L" | 출입구 ";
            for (int d = West; d >= North; --d) title << ((module.ports & Port(d)) ? L'1' : L'0');
            title << L" | 모듈 " << module.x << L',' << module.y;
        }
        title << L" | 적 " << enemyHealth_ << L"/3 | FPS " << static_cast<int>(fps);
    }
    return title.str();
}

void ModulePrototype::Render(Renderer& renderer, const world::FloatingOrigin&, const world::CameraView& camera) const
{
    const auto height = PlayerHeight();
    const auto view = world::MakeTerrainViewTransform({}, camera, static_cast<float>(height), depthRange);
    renderer.DrawRetainedSurface(*surface_, terrainStarts_, terrainCounts_, view, false);
    if (debug_) renderer.DrawRetainedSurface(*surface_, debugStarts_, debugCounts_, view, true);
    if (strikeTimer_ <= 0) return;
    const RenderTint color = strike_ == Strike::Slash ? RenderTint{0.98f, 0.65f, 0.22f, 0.5f}
        : strike_ == Strike::Pierce ? RenderTint{0.42f, 0.84f, 1, 0.5f} : RenderTint{0.98f, 0.37f, 0.37f, 0.5f};
    const auto draw = [&](const Face& face, RenderTint tint) { DrawFace(renderer, face, tint, camera, height); };
    const auto p = strikeOrigin_;
    const auto h = strikeHeight_ + 0.08;
    if (strike_ == Strike::Pierce)
    {
        const Point side{-strikeFacing_.y * 0.9, strikeFacing_.x * 0.9};
        const Point tip{p.x + strikeFacing_.x * 7, p.y + strikeFacing_.y * 7};
        draw({{{{p.x+side.x,p.y+side.y},h}, {{tip.x+side.x,tip.y+side.y},h},
            {{tip.x-side.x,tip.y-side.y},h}, {{p.x-side.x,p.y-side.y},h}}}, color);
    }
    else
    {
        const bool circle = strike_ == Strike::Hit;
        const double start = circle ? 0 : std::atan2(strikeFacing_.y, strikeFacing_.x) - pi / 4;
        const double sweep = circle ? 2 * pi : pi / 2, radius = circle ? 3 : 4.5;
        constexpr int count = 24;
        for (int i = 0; i < count; ++i)
        {
            const auto a = start + sweep * i / count, b = start + sweep * (i + 1) / count;
            draw({{{p,h}, {{p.x+std::cos(a)*radius,p.y+std::sin(a)*radius},h},
                {{p.x+std::cos(b)*radius,p.y+std::sin(b)*radius},h}, {p,h}}}, color);
        }
    }
}

void ModulePrototype::RenderFigure(Renderer& renderer, const world::CameraView& camera, bool enemy) const
{
    if (enemy && enemyHealth_ <= 0) return;
    const auto p = enemy ? enemy_ : player_;
    const double h = map_.Sample(p)->elevation, height = PlayerHeight();
    const auto draw = [&](const Face& face, RenderTint tint) { DrawFace(renderer, face, tint, camera, height); };
    const RenderTint color = enemy ? RenderTint{0.89f, 0.33f, 0.24f, 1} : RenderTint{0.38f, 0.89f, 0.93f, 1};
    Box({p.x - 0.42, p.y - 0.42, p.x + 0.42, p.y + 0.42}, h, h + 1.4, color, draw);
    Box({p.x - 0.26, p.y - 0.26, p.x + 0.26, p.y + 0.26}, h + 1.4, h + 1.9, Shade(color, 0.80f), draw);
    if (!enemy)
    {
        const world::ScreenPoint marker[]{{-3, 21}, {3, 21}, {3, 25}, {-3, 25}};
        renderer.DrawSolidQuad(marker, color.red, color.green, color.blue, 1);
    }
}
}
