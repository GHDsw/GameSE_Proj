#include "CombatModels.h"

#include <Windows.h>
#include <DirectXMath.h>
#include <wincodec.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include "../Dependencies/glew.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace wuxia::combat
{
namespace
{
using namespace DirectX;
using namespace winrt::Windows::Data::Json;

void Require(bool condition, const char* error)
{
    if (!condition) throw std::runtime_error(error);
}

struct Bytes
{
    const char* data;
    std::size_t size;
    Bytes Slice(std::size_t offset, std::size_t length) const
    {
        Require(offset <= size && length <= size - offset, "Invalid GLB buffer range");
        return {data + offset, length};
    }
    template<class T> T Read(std::size_t offset) const
    {
        T value;
        std::memcpy(&value, Slice(offset, sizeof(T)).data, sizeof(T));
        return value;
    }
};

unsigned Number(const JsonObject& object, const wchar_t* name, unsigned fallback = 0)
{
    const double value = object.GetNamedNumber(name, fallback);
    Require(value >= 0 && value <= std::numeric_limits<unsigned>::max() && std::floor(value) == value,
        "Invalid GLB integer");
    return static_cast<unsigned>(value);
}

// The supplied Blender exports use one binary buffer, indexed triangles and embedded textures.
class Glb
{
public:
    explicit Glb(const std::filesystem::path& file)
    {
        std::ifstream stream(file, std::ios::binary | std::ios::ate);
        if (!stream) throw std::runtime_error("Could not open " + file.string());
        const std::streamoff length = stream.tellg();
        Require(length >= 20 && length <= std::numeric_limits<std::uint32_t>::max(), "Invalid GLB file size");
        storage_.resize(static_cast<std::size_t>(length));
        stream.seekg(0);
        Require(static_cast<bool>(stream.read(storage_.data(), length)), "Incomplete GLB file");
        const Bytes data{storage_.data(), storage_.size()};
        Require(data.Read<std::uint32_t>(0) == 0x46546c67 && data.Read<std::uint32_t>(4) == 2
            && data.Read<std::uint32_t>(8) == data.size, "Invalid GLB header");
        const std::size_t jsonSize = data.Read<std::uint32_t>(12);
        Require(data.Read<std::uint32_t>(16) == 0x4e4f534a, "Missing GLB JSON chunk");
        const auto json = data.Slice(20, jsonSize);
        root = JsonObject::Parse(winrt::to_hstring(std::string_view(json.data, json.size)));
        const std::size_t binaryHeader = 20 + jsonSize;
        Require(data.Read<std::uint32_t>(binaryHeader + 4) == 0x004e4942, "Missing GLB binary chunk");
        binary_ = data.Slice(binaryHeader + 8, data.Read<std::uint32_t>(binaryHeader));
        views_ = root.GetNamedArray(L"bufferViews");
        accessors_ = root.GetNamedArray(L"accessors");
    }

    Bytes View(unsigned index) const
    {
        const auto view = views_.GetObjectAt(index);
        Require(Number(view, L"buffer") == 0, "Unsupported GLB external buffer");
        return binary_.Slice(Number(view, L"byteOffset"), Number(view, L"byteLength"));
    }

    template<class T> std::vector<T> Accessor(unsigned index, unsigned component, const wchar_t* type) const
    {
        const auto accessor = accessors_.GetObjectAt(index);
        Require(Number(accessor, L"componentType") == component && accessor.GetNamedString(L"type") == type
            && !accessor.HasKey(L"sparse"), "Unsupported GLB accessor format");
        const unsigned viewIndex = Number(accessor, L"bufferView");
        const auto view = View(viewIndex);
        const std::size_t offset = Number(accessor, L"byteOffset");
        const std::size_t count = Number(accessor, L"count");
        const auto stride = Number(views_.GetObjectAt(viewIndex), L"byteStride", sizeof(T));
        Require(stride >= sizeof(T) && count > 0, "Invalid GLB accessor layout");
        const auto source = view.Slice(offset, (count - 1) * stride + sizeof(T));
        std::vector<T> result(count);
        if (stride == sizeof(T)) std::memcpy(result.data(), source.data, source.size);
        else for (std::size_t i = 0; i < count; ++i) result[i] = view.Read<T>(offset + i * stride);
        return result;
    }

    JsonObject root;

private:
    std::vector<char> storage_;
    Bytes binary_{};
    JsonArray views_{nullptr}, accessors_{nullptr};
};

struct Transform
{
    XMFLOAT3 translation{0, 0, 0}, scale{1, 1, 1};
    XMFLOAT4 rotation{0, 0, 0, 1};

    XMMATRIX Matrix() const
    {
        return XMMatrixScalingFromVector(XMLoadFloat3(&scale)) * XMMatrixRotationQuaternion(XMLoadFloat4(&rotation))
            * XMMatrixTranslationFromVector(XMLoadFloat3(&translation));
    }
};

XMFLOAT3 ReadVec3(const JsonObject& value, const wchar_t* key, XMFLOAT3 fallback)
{
    const auto array = value.GetNamedArray(key, nullptr);
    if (!array) return fallback;
    return {static_cast<float>(array.GetNumberAt(0)), static_cast<float>(array.GetNumberAt(1)),
        static_cast<float>(array.GetNumberAt(2))};
}

struct Node
{
    Transform rest;
    std::vector<unsigned> children;
};

void CheckNodeTree(const std::vector<Node>& nodes, unsigned index, std::vector<bool>& visited)
{
    Require(index < nodes.size() && !visited[index], "Invalid GLB scene tree");
    visited[index] = true;
    for (const unsigned child : nodes[index].children) CheckNodeTree(nodes, child, visited);
}

enum class ChannelPath { Translation, Rotation, Scale };

struct Channel
{
    unsigned node;
    ChannelPath path;
    bool step;
    std::vector<float> times;
    std::vector<XMFLOAT4> values;

    void Apply(Transform& pose, float time) const
    {
        const auto following = std::upper_bound(times.begin(), times.end(), time);
        const auto next = static_cast<std::size_t>(following - times.begin());
        const auto left = next == 0 ? 0 : next - 1;
        XMVECTOR value = XMLoadFloat4(&values[left]);
        if (!step && next != 0 && next < times.size())
        {
            const float t = (time - times[left]) / (times[next] - times[left]);
            const XMVECTOR right = XMLoadFloat4(&values[next]);
            value = path == ChannelPath::Rotation ? XMQuaternionSlerp(value, right, t) : XMVectorLerp(value, right, t);
        }
        switch (path)
        {
        case ChannelPath::Rotation: XMStoreFloat4(&pose.rotation, XMQuaternionNormalize(value)); break;
        case ChannelPath::Translation: XMStoreFloat3(&pose.translation, value); break;
        case ChannelPath::Scale: XMStoreFloat3(&pose.scale, value); break;
        }
    }
};

struct Clip
{
    std::vector<Channel> channels;
    float duration = 0.0f;
};

constexpr std::array<const wchar_t*, 9> ClipNames{
    L"Idle", L"CombatIdle", L"Run", L"Guard", L"HitReact", L"Fall", L"Attack_Slash", L"Attack_Pierce", L"Attack_Strike"};

struct Vertex
{
    XMFLOAT3 position, normal;
    XMFLOAT2 uv;
};

struct Model
{
    std::vector<Vertex> vertices, posed;
    std::vector<std::uint16_t> indices;
    std::vector<std::array<std::uint8_t, 4>> joints;
    std::vector<XMFLOAT4> weights;
    std::vector<unsigned> jointNodes, roots;
    std::vector<XMFLOAT4X4> inverseBind, world, skin;
    std::vector<Node> nodes;
    std::vector<Transform> transforms;
    std::array<Clip, ClipNames.size()> clips;
    int hand = -1, hips = -1;
    unsigned meshNode = std::numeric_limits<unsigned>::max();
    GLuint texture = 0;
    ModelPose lastPose{Motion::Idle, -1.0f};

    ~Model() { if (texture && wglGetCurrentContext()) glDeleteTextures(1, &texture); }

    void UpdateNode(unsigned node, FXMMATRIX parent)
    {
        const XMMATRIX matrix = transforms[node].Matrix() * parent;
        XMStoreFloat4x4(&world[node], matrix);
        for (const auto child : nodes[node].children) UpdateNode(child, matrix);
    }

    void UpdatePose(ModelPose pose)
    {
        const auto& clip = clips[static_cast<std::size_t>(pose.motion)];
        const bool loop = pose.motion == Motion::Idle || pose.motion == Motion::CombatIdle || pose.motion == Motion::Run;
        float time = pose.seconds;
        if (clip.duration > 0.0f && loop) time = std::fmod(time, clip.duration);
        if (pose.motion == Motion::Guard) time = std::min(time, clip.duration * 0.60f);
        if (pose.motion >= Motion::Slash) time = pose.seconds * clip.duration;
        if (lastPose.motion == pose.motion && lastPose.seconds == time) return;
        lastPose = {pose.motion, time};
        for (std::size_t i = 0; i < nodes.size(); ++i) transforms[i] = nodes[i].rest;
        for (const auto& channel : clip.channels) channel.Apply(transforms[channel.node], time);
        // Combat simulation supplies world position. Keep locomotion cycles in place.
        if (hips >= 0 && pose.motion != Motion::Fall)
        {
            transforms[hips].translation.x = nodes[hips].rest.translation.x;
            transforms[hips].translation.z = nodes[hips].rest.translation.z;
        }
        for (const unsigned root : roots) UpdateNode(root, XMMatrixIdentity());
        for (std::size_t i = 0; i < jointNodes.size(); ++i)
            XMStoreFloat4x4(&skin[i], XMLoadFloat4x4(&inverseBind[i]) * XMLoadFloat4x4(&world[jointNodes[i]]));

        for (std::size_t i = 0; i < joints.size(); ++i)
        {
            const auto& vertex = vertices[i];
            const std::array<float, 4> weight{weights[i].x, weights[i].y, weights[i].z, weights[i].w};
            auto position = XMVectorZero();
            auto normal = XMVectorZero();
            for (std::size_t j = 0; j < weight.size(); ++j)
            {
                if (weight[j] == 0.0f) continue;
                const auto joint = XMLoadFloat4x4(&skin[joints[i][j]]);
                position = XMVectorMultiplyAdd(XMVector3TransformCoord(XMLoadFloat3(&vertex.position), joint), XMVectorReplicate(weight[j]), position);
                normal = XMVectorMultiplyAdd(XMVector3TransformNormal(XMLoadFloat3(&vertex.normal), joint), XMVectorReplicate(weight[j]), normal);
            }
            XMStoreFloat3(&posed[i].position, position);
            XMStoreFloat3(&posed[i].normal, normal);
        }
    }

    void Draw(FXMMATRIX transform, float r, float g, float b) const
    {
        const auto& mesh = joints.empty() ? vertices : posed;
        XMFLOAT4X4 matrix;
        XMStoreFloat4x4(&matrix, joints.empty() ? XMLoadFloat4x4(&world[meshNode]) * transform : transform);
        glLoadMatrixf(&matrix._11);
        glColor3f(r, g, b);
        glBindTexture(GL_TEXTURE_2D, texture);
        glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &mesh[0].position);
        glNormalPointer(GL_FLOAT, sizeof(Vertex), &mesh[0].normal);
        glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &mesh[0].uv);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indices.size()), GL_UNSIGNED_SHORT, indices.data());
    }
};

void LoadTexture(Model& model, Bytes encoded)
{
    auto factory = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
    winrt::com_ptr<IWICStream> stream;
    winrt::check_hresult(factory->CreateStream(stream.put()));
    winrt::check_hresult(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(encoded.data)), static_cast<DWORD>(encoded.size)));
    winrt::com_ptr<IWICBitmapDecoder> decoder;
    winrt::check_hresult(factory->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnLoad, decoder.put()));
    winrt::com_ptr<IWICBitmapFrameDecode> frame;
    winrt::check_hresult(decoder->GetFrame(0, frame.put()));
    winrt::com_ptr<IWICFormatConverter> image;
    winrt::check_hresult(factory->CreateFormatConverter(image.put()));
    winrt::check_hresult(image->Initialize(frame.get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
    UINT width = 0, height = 0;
    winrt::check_hresult(image->GetSize(&width, &height));
    Require(width > 0 && height > 0 && width <= 4096 && height <= 4096, "Unsupported GLB texture dimensions");
    std::vector<BYTE> pixels(width * height * 4);
    winrt::check_hresult(image->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data()));

    glGenTextures(1, &model.texture);
    glBindTexture(GL_TEXTURE_2D, model.texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    Require(model.texture != 0 && glGetError() == GL_NO_ERROR, "Could not upload GLB texture");
}

void LoadAnimations(const Glb& glb, Model& model)
{
    const auto animations = glb.root.GetNamedArray(L"animations", JsonArray{});
    for (const auto& value : animations)
    {
        const auto animation = value.GetObject();
        const auto name = animation.GetNamedString(L"name");
        const auto clip = std::find_if(ClipNames.begin(), ClipNames.end(), [&](const auto match) { return name == match; });
        if (clip == ClipNames.end()) continue;
        auto& result = model.clips[clip - ClipNames.begin()];
        const auto samplers = animation.GetNamedArray(L"samplers");
        for (const auto& entry : animation.GetNamedArray(L"channels"))
        {
            const auto source = entry.GetObject();
            const auto target = source.GetNamedObject(L"target");
            const auto path = target.GetNamedString(L"path");
            Require(path == L"rotation" || path == L"translation" || path == L"scale", "Unsupported GLB animation channel");
            const auto sampler = samplers.GetObjectAt(Number(source, L"sampler"));
            const auto interpolation = sampler.GetNamedString(L"interpolation", L"LINEAR");
            Require(interpolation == L"LINEAR" || interpolation == L"STEP", "Unsupported GLB interpolation");
            Channel channel{Number(target, L"node"), path == L"rotation" ? ChannelPath::Rotation
                : (path == L"translation" ? ChannelPath::Translation : ChannelPath::Scale), interpolation == L"STEP", {}, {}};
            const unsigned output = Number(sampler, L"output");
            channel.times = glb.Accessor<float>(Number(sampler, L"input"), 5126, L"SCALAR");
            if (channel.path == ChannelPath::Rotation)
                channel.values = glb.Accessor<XMFLOAT4>(output, 5126, L"VEC4");
            else
                for (const auto& sample : glb.Accessor<XMFLOAT3>(output, 5126, L"VEC3"))
                    channel.values.emplace_back(sample.x, sample.y, sample.z, 0.0f);
            Require(channel.node < model.nodes.size() && channel.values.size() == channel.times.size(), "Invalid GLB animation channel");
            result.duration = std::max(result.duration, channel.times.back());
            result.channels.push_back(std::move(channel));
        }
    }
}

std::unique_ptr<Model> LoadModel(const std::filesystem::path& file)
{
    const Glb glb(file);
    auto model = std::make_unique<Model>();
    const auto nodes = glb.root.GetNamedArray(L"nodes");
    const auto roots = glb.root.GetNamedArray(L"scenes").GetObjectAt(Number(glb.root, L"scene")).GetNamedArray(L"nodes");
    for (const auto& root : roots) model->roots.push_back(static_cast<unsigned>(root.GetNumber()));
    unsigned meshIndex = 0;
    for (const auto& entry : nodes)
    {
        const auto node = entry.GetObject();
        const auto index = static_cast<unsigned>(model->nodes.size());
        const auto name = node.GetNamedString(L"name", L"");
        if (name == L"mixamorig:RightHand") model->hand = index;
        if (name == L"mixamorig:Hips") model->hips = index;
        if (node.HasKey(L"mesh")) { meshIndex = Number(node, L"mesh"); model->meshNode = index; }
        Node bone;
        bone.rest.translation = ReadVec3(node, L"translation", {0, 0, 0});
        bone.rest.scale = ReadVec3(node, L"scale", {1, 1, 1});
        const auto rotation = node.GetNamedArray(L"rotation", nullptr);
        if (rotation)
            bone.rest.rotation = {static_cast<float>(rotation.GetNumberAt(0)), static_cast<float>(rotation.GetNumberAt(1)),
                static_cast<float>(rotation.GetNumberAt(2)), static_cast<float>(rotation.GetNumberAt(3))};
        for (const auto& child : node.GetNamedArray(L"children", JsonArray{}))
            bone.children.push_back(static_cast<unsigned>(child.GetNumber()));
        model->nodes.push_back(std::move(bone));
    }
    std::vector<bool> visited(model->nodes.size());
    for (const unsigned root : model->roots) CheckNodeTree(model->nodes, root, visited);
    Require(model->meshNode < visited.size() && visited[model->meshNode], "GLB mesh is outside its scene");
    const auto primitives = glb.root.GetNamedArray(L"meshes").GetObjectAt(meshIndex).GetNamedArray(L"primitives");
    const auto primitive = primitives.GetObjectAt(0);
    Require(primitives.Size() == 1 && Number(primitive, L"mode", 4) == 4, "Unsupported GLB mesh layout");
    const auto attributes = primitive.GetNamedObject(L"attributes");
    const auto positions = glb.Accessor<XMFLOAT3>(Number(attributes, L"POSITION"), 5126, L"VEC3");
    const auto normals = glb.Accessor<XMFLOAT3>(Number(attributes, L"NORMAL"), 5126, L"VEC3");
    const auto uv = glb.Accessor<XMFLOAT2>(Number(attributes, L"TEXCOORD_0"), 5126, L"VEC2");
    model->indices = glb.Accessor<std::uint16_t>(Number(primitive, L"indices"), 5123, L"SCALAR");
    Require(positions.size() == normals.size() && positions.size() == uv.size()
        && *std::max_element(model->indices.begin(), model->indices.end()) < positions.size(), "Invalid GLB geometry");
    for (std::size_t i = 0; i < positions.size(); ++i) model->vertices.push_back({positions[i], normals[i], uv[i]});
    if (attributes.HasKey(L"JOINTS_0"))
    {
        const auto skin = glb.root.GetNamedArray(L"skins").GetObjectAt(Number(nodes.GetObjectAt(model->meshNode), L"skin"));
        for (const auto& joint : skin.GetNamedArray(L"joints"))
        {
            const auto index = static_cast<unsigned>(joint.GetNumber());
            Require(index < visited.size() && visited[index], "GLB joint is outside its scene");
            model->jointNodes.push_back(index);
        }
        model->inverseBind = glb.Accessor<XMFLOAT4X4>(Number(skin, L"inverseBindMatrices"), 5126, L"MAT4");
        model->joints = glb.Accessor<std::array<std::uint8_t, 4>>(Number(attributes, L"JOINTS_0"), 5121, L"VEC4");
        model->weights = glb.Accessor<XMFLOAT4>(Number(attributes, L"WEIGHTS_0"), 5126, L"VEC4");
        Require(model->inverseBind.size() == model->jointNodes.size() && model->joints.size() == positions.size()
            && model->weights.size() == positions.size(), "Invalid GLB skin");
        for (const auto& joints : model->joints)
            Require(*std::max_element(joints.begin(), joints.end()) < model->jointNodes.size(), "Invalid GLB joint index");
        model->skin.resize(model->jointNodes.size());
        model->posed = model->vertices;
        LoadAnimations(glb, *model);
    }
    model->transforms.resize(model->nodes.size());
    model->world.resize(model->nodes.size());
    model->UpdatePose({});
    const auto material = glb.root.GetNamedArray(L"materials").GetObjectAt(Number(primitive, L"material"));
    const auto texture = material.GetNamedObject(L"pbrMetallicRoughness").GetNamedObject(L"baseColorTexture");
    const auto source = glb.root.GetNamedArray(L"textures").GetObjectAt(Number(texture, L"index"));
    const auto image = glb.root.GetNamedArray(L"images").GetObjectAt(Number(source, L"source"));
    LoadTexture(*model, glb.View(Number(image, L"bufferView")));
    return model;
}

XMMATRIX Placement(Vec2 position, Vec2 facing, float scale)
{
    return XMMatrixScaling(scale, scale, scale) * XMMatrixRotationY(std::atan2(facing.x, facing.z))
        * XMMatrixTranslation(position.x, 0, position.z);
}

struct WeaponAsset { const wchar_t* name; float length; float grip; };
constexpr std::array<WeaponAsset, 5> WeaponAssets{{
    {L"Wuxia_Weapon_Jian.glb", 1.00f, 0.15f},
    {L"Wuxia_Weapon_Dao.glb", 0.95f, 0.17f},
    {L"Wuxia_Weapon_Guandao.glb", 2.00f, 0.38f},
    {L"Wuxia_Weapon_Qiang.glb", 1.98f, 0.42f},
    {L"Wuxia_Weapon_Gun.glb", 1.73f, 0.48f},
}};
constexpr float FighterHeight = 1.85f;
}

struct CombatModels::Impl
{
    std::unique_ptr<Model> martial, villager, rock;
    std::array<std::unique_ptr<Model>, WeaponAssets.size()> weapons;
};

CombatModels::CombatModels(const std::filesystem::path& assets) : impl_(std::make_unique<Impl>())
{
    impl_->martial = LoadModel(assets / L"Wuxia_NPC_Martial_Artist_Animated.glb");
    impl_->villager = LoadModel(assets / L"Wuxia_NPC_Villager_Animated.glb");
    impl_->rock = LoadModel(assets / L"Wuxia_Environment_Low_Rock.glb");
    for (std::size_t i = 0; i < WeaponAssets.size(); ++i) impl_->weapons[i] = LoadModel(assets / WeaponAssets[i].name);
    Require(impl_->martial->hand >= 0, "The martial artist rig is missing its right hand");
    for (const auto& clip : impl_->martial->clips) Require(clip.duration > 0.0f, "The martial artist is missing a combat animation");
}

CombatModels::~CombatModels() = default;

void CombatModels::Begin(int width, int height, float pixelsPerMeter, float yOffset) const
{
    glUseProgram(0);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_COLOR_MATERIAL);
    glEnable(GL_NORMALIZE);
    glEnable(GL_TEXTURE_2D);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);

    const float x = 2 * pixelsPerMeter / width;
    const float y = 2 * pixelsPerMeter / height;
    const XMFLOAT4X4 matrix(0.8660254f * x, 0.5f * y, 0.028f, 0, 0, y, -0.028f, 0,
        -0.8660254f * x, 0.5f * y, 0.028f, 0, 0, 2 * yOffset / height, 0, 1);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(&matrix._11);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    constexpr float light[]{-0.45f, 1.0f, -0.5f, 0};
    constexpr float ambient[]{0.48f, 0.48f, 0.48f, 1};
    constexpr float diffuse[]{0.82f, 0.82f, 0.82f, 1};
    glLightfv(GL_LIGHT0, GL_POSITION, light);
    glLightfv(GL_LIGHT0, GL_AMBIENT, ambient);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
}

void CombatModels::DrawFighter(const Fighter& fighter, Weapon equipped, ModelPose pose, bool player)
{
    const Vec2 facing = fighter.action.slot >= 0 ? fighter.action.direction : fighter.facing;
    const auto transform = Placement(fighter.position, facing, FighterHeight);
    auto& model = *impl_->martial;
    model.UpdatePose(pose);
    model.Draw(transform, player ? 0.80f : 1.0f, player ? 0.98f : 0.76f, player ? 1.0f : 0.62f);

    const auto index = static_cast<std::size_t>(equipped);
    const auto& config = WeaponAssets[index];
    const auto hand = XMLoadFloat4x4(&model.world[model.hand]);
    const auto grip = XMMatrixTranslation(0, -config.grip, 0) * XMMatrixScaling(
        config.length / FighterHeight, config.length / FighterHeight, config.length / FighterHeight)
        * XMMatrixRotationX(-XM_PIDIV2) * XMMatrixTranslation(0.019f, 0.060f, 0.006f);
    impl_->weapons[index]->Draw(grip * hand * transform, 1, 1, 1);
}

void CombatModels::DrawScenery(float seconds)
{
    auto& villager = *impl_->villager;
    villager.UpdatePose({Motion::Idle, seconds});
    villager.Draw(Placement({7.65f, 1.9f}, {-7.65f, -1.9f}, 1.68f), 0.88f, 0.88f, 0.88f);
    impl_->rock->Draw(Placement({-7.8f, -4.1f}, {1, 0}, 1.48f), 0.81f, 0.86f, 0.84f);
    impl_->rock->Draw(Placement({7.7f, 4.3f}, {-1, 0}, 1.35f), 0.81f, 0.86f, 0.84f);
}

void CombatModels::End() const
{
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_NORMALIZE);
    glDisable(GL_COLOR_MATERIAL);
    glDisable(GL_LIGHT0);
    glDisable(GL_LIGHTING);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}
}
