#if defined(NSO_RLGL)   /* NSO: the SK importers of the RLGL build, one parser function each in NsoRes' type table.
                         * The old *Factory.cpp files next to this one stay under #if !defined(NSO_RLGL). */
#include <functional>
#include <nlohmann/json.hpp>
#include <tinyxml2.h>
#include "stb_image.h"
#include "spdlog/spdlog.h"
#include "ship/resource/ResourceLoader.h"
#include "ship/resource/ResourceFactory.h"
#include "ship/utils/StrHash64.h"
#include "ship/utils/binarytools/BinaryReader.h"
#include "fast/lus_gbi.h"
#include "port/Engine.h"
#include "ResourceUtil.h"
#include "../type/ResourceType.h"
#include "../type/AudioBank.h"
#include "../type/AudioSample.h"
#include "../type/AudioSequence.h"
#include "../type/Array.h"
#include "../type/GenericArray.h"
#include "../type/CPU.h"
#include "../type/Vec3fArray.h"
#include "../type/Vec3sArray.h"
#include "../type/CourseVtx.h"
#include "../type/TrackSections.h"
#include "../type/TrackPathPointData.h"
#include "../type/SpawnData.h"
#include "../type/UnkSpawnData.h"
#include "../type/Minimap.h"

uint8_t* NsoDecodeRgba(const char* fileType, const void* data, size_t size, int* w, int* h);   // nsores.cpp (host raylib)

namespace {
using Init = std::shared_ptr<Ship::ResourceInitData>;
using Parse = std::function<std::shared_ptr<Ship::IResource>(Ship::File&, Init)>;

class Importer final : public Ship::ResourceFactory {
  public:
    explicit Importer(Parse parse) : mParse(std::move(parse)) {
    }
    std::shared_ptr<Ship::IResource> ReadResource(std::shared_ptr<Ship::File> file, Init init) override {
        return FileHasValidFormatAndReader(file, init) ? mParse(*file, init) : nullptr;
    }

  protected:
    bool FileHasValidFormatAndReader(std::shared_ptr<Ship::File> file, Init init) override {
        return file && init &&
               (init->Format == RESOURCE_FORMAT_XML
                    ? std::holds_alternative<std::shared_ptr<tinyxml2::XMLDocument>>(file->Reader)
                    : std::holds_alternative<std::shared_ptr<Ship::BinaryReader>>(file->Reader));
    }

  private:
    Parse mParse;
};

Ship::BinaryReader& Bin(Ship::File& f) {
    return *std::get<std::shared_ptr<Ship::BinaryReader>>(f.Reader);
}
tinyxml2::XMLElement* Xml(Ship::File& f) {
    return std::get<std::shared_ptr<tinyxml2::XMLDocument>>(f.Reader)->FirstChildElement();
}
// The archives are little endian like the host, so these records are read as they are laid out in memory
static_assert(sizeof(CPUBehaviour) == 8 && sizeof(ActorSpawnData) == 8 && sizeof(UnkActorSpawnData) == 10 &&
              sizeof(CourseVtxData) == 14 && sizeof(TrackPathPoint) == 8 && sizeof(Fast::F3DVtx) == 16);
template <class T> T Raw(Ship::BinaryReader& r) {
    T t{};
    r.Read(reinterpret_cast<char*>(&t), sizeof(T));
    return t;
}
template <class R, class T, class F> Parse List(std::vector<T> R::*list, F read) {   // u32 count, then the items
    return [list, read](Ship::File& f, Init init) -> std::shared_ptr<Ship::IResource> {
        auto res = std::make_shared<R>(init);
        auto& r = Bin(f);
        for (uint32_t i = 0, n = r.ReadUInt32(); i < n; i++) {
            (res.get()->*list).push_back(read(r));
        }
        return res;
    };
}

AdsrEnvelope* Envelope(Ship::BinaryReader& r) {   // stored byte swapped, as the audio driver reads it
    const uint32_t n = r.ReadUInt32();
    AdsrEnvelope* e = n ? new AdsrEnvelope[n] : nullptr;
    for (uint32_t j = 0; j < n; j++) {
        e[j].delay = __builtin_bswap16(r.ReadInt16());
        e[j].arg = __builtin_bswap16(r.ReadInt16());
    }
    return e;
}
void Sound(Ship::BinaryReader& r, AudioBankSound& s) {
    s.sample = SM64::LoadChild<AudioBankSample*>(r.ReadString().c_str());
    s.tuning = r.ReadFloat();
}

std::shared_ptr<Ship::IResource> AudioBank(Ship::File& f, Init init) {
    auto bank = std::make_shared<SM64::AudioBank>(init);
    auto& r = Bin(f);
    const uint8_t bankId = r.ReadUInt32();
    const uint32_t instrumentCount = r.ReadUInt32();
    for (uint32_t i = 0; i < instrumentCount; i++) {
        if (!r.ReadUByte()) {
            bank->instruments.push_back(nullptr);
            continue;
        }
        auto* in = new Instrument();
        in->loaded = 1;
        in->releaseRate = r.ReadUByte();
        in->normalRangeLo = r.ReadUByte();
        in->normalRangeHi = r.ReadUByte();
        in->envelope = Envelope(r);
        const uint32_t sounds = r.ReadUInt32();
        if (sounds & 1) Sound(r, in->lowNotesSound);
        if (sounds & 2) Sound(r, in->normalNotesSound);
        if (sounds & 4) Sound(r, in->highNotesSound);
        bank->instruments.push_back(in);
    }
    const uint32_t drumCount = r.ReadUInt32();
    for (uint32_t i = 0; i < drumCount; i++) {
        auto* drum = new Drum();
        drum->releaseRate = r.ReadUByte();
        drum->pan = r.ReadUByte();
        drum->loaded = 1;
        drum->envelope = Envelope(r);
        Sound(r, drum->sound);
        bank->drums.push_back(drum);
    }
    bank->mData = { bankId, (uint8_t)instrumentCount, (uint8_t)drumCount, bank->instruments.data(), bank->drums.data() };
    return bank;
}

std::shared_ptr<Ship::IResource> AudioSample(Ship::File& f, Init init) {
    auto s = std::make_shared<SM64::AudioSample>(init);
    auto& r = Bin(f);
    s->loop.start = r.ReadUInt32();
    s->loop.end = r.ReadUInt32();
    s->loop.count = r.ReadInt32();
    s->loop.pad = r.ReadInt32();
    const uint32_t stateSize = r.ReadUInt32();
    s->loop.state = stateSize ? new int16_t[stateSize] : nullptr;
    if (stateSize) r.Read(reinterpret_cast<char*>(s->loop.state), stateSize * sizeof(int16_t));
    s->book.order = r.ReadInt32();
    s->book.npredictors = r.ReadInt32();
    const uint32_t tableSize = r.ReadUInt32();
    s->book.book = new int16_t[tableSize];
    r.Read(reinterpret_cast<char*>(s->book.book), tableSize * sizeof(int16_t));
    const int32_t sampleSize = r.ReadInt32();
    char* sampleData = new char[sampleSize];
    r.Read(sampleData, sampleSize);
    s->mData.unused = 0;
    s->mData.loaded = 1;
    s->mData.loop = &s->loop;
    s->mData.book = &s->book;
    s->mData.sampleAddr = reinterpret_cast<uint8_t*>(sampleData);
    s->mData.sampleSize = sampleSize;
    return s;
}

std::shared_ptr<Ship::IResource> AudioSequence(Ship::File& f, Init init) {
    auto seq = std::make_shared<SM64::AudioSequence>(init);
    auto& r = Bin(f);
    const uint8_t id = r.ReadUInt32();
    const size_t bankCount = r.ReadUInt32();
    for (size_t i = 0; i < bankCount; i++) {
        seq->banks.push_back(GameEngine::GetBankIdByName(r.ReadString()));
    }
    const size_t size = r.ReadUInt32();
    for (size_t i = 0; i < size; i++) {
        seq->sampleData.push_back(r.ReadUByte());
    }
    seq->mData.bankCount = bankCount;
    seq->mData.banks = seq->banks.data();
    seq->mData.data = seq->sampleData.data();
    seq->mData.id = id;
    for (const char* ext : { ".wav", ".ogg", ".mp3", ".flac", ".WAV", ".OGG", ".MP3", ".FLAC" }) {   // custom music
        auto custom = Ship::Context::GetRawInstance()->GetResourceManager()->LoadFileProcess(init->Path + ext);
        if (custom == nullptr) continue;
        seq->sampleData = std::vector<uint8_t>(custom->Buffer->begin(), custom->Buffer->end());
        auto meta = Ship::Context::GetRawInstance()->GetResourceManager()->LoadFileProcess(init->Path + ".json");
        if (meta != nullptr) {
            auto json = nlohmann::json::parse(std::string(meta->Buffer->begin(), meta->Buffer->end()));
            HMAS_Info info;
            info.name = json.value("name", "");
            info.author = json.value("author", "");
            info.date = json.value("date", "");
            if (json.contains("loop")) {
                info.loop.start = json["loop"].value("start", -1);
                info.loop.end = json["loop"].value("end", -1);
            }
            GameEngine::Instance->gHMAS->RegisterSound(id, seq->sampleData.data(), seq->sampleData.size(), info);
        } else {
            GameEngine::Instance->gHMAS->RegisterSound(id, seq->sampleData.data(), seq->sampleData.size());
        }
        break;
    }
    return seq;
}

std::shared_ptr<Ship::IResource> Array(Ship::File& f, Init init) {
    auto array = std::make_shared<MK64::Array>(init);
    auto& r = Bin(f);
    array->ArrayType = (MK64::ArrayResourceType)r.ReadUInt32();
    array->ArrayCount = r.ReadUInt32();
    for (uint32_t i = 0; i < array->ArrayCount; i++) {
        if (array->ArrayType == MK64::ArrayResourceType::Vertex) {
            array->Vertices.push_back(Raw<Fast::F3DVtx>(r));
            continue;
        }
        array->ArrayScalarType = (MK64::ScalarType)r.ReadUInt32();
        const int iter = array->ArrayType == MK64::ArrayResourceType::Vector ? r.ReadUInt32() : 1;
        for (int k = 0; k < iter; k++) {
            MK64::ScalarData data;
            if (array->ArrayScalarType == MK64::ScalarType::ZSCALAR_S16) {
                data.s16 = r.ReadInt16();
            } else if (array->ArrayScalarType == MK64::ScalarType::ZSCALAR_U16) {
                data.u16 = r.ReadUInt16();
            } else {
                throw std::runtime_error("ARRAY FACTORY TYPE NOT IMPLEMENTED");
            }
            array->Scalars.push_back(data);
        }
    }
    return array;
}

std::shared_ptr<Ship::IResource> GenericArray(Ship::File& f, Init init) {   // the elements as raw bytes
    static const uint8_t kSize[] = { 1, 1, 2, 2, 4, 4, 8, 4, 8, 8, 12, 6, 12, 12, 16, 8 };   // by SF64::ArrayType
    auto arr = std::make_shared<SF64::GenericArray>(init);
    auto& r = Bin(f);
    const uint32_t type = r.ReadUInt32(), count = r.ReadUInt32();
    if (count != 0 && type >= std::size(kSize)) throw std::runtime_error("UNIMPLEMENTED GENERICARRAY TYPE");
    arr->mData.resize(count ? (size_t)count * kSize[type] : 0);
    r.Read(reinterpret_cast<char*>(arr->mData.data()), arr->mData.size());
    return arr;
}

std::shared_ptr<Ship::IResource> Minimap(Ship::File& f, Init init) {   // a PNG, kept as 4 bit gray
    auto map = std::make_shared<MK64::Minimap>(init);
    int width = 0, height = 0;
#if defined(NSO_RLGL_STBI)   /* the original; define this to bring it back */
    stbi_uc* data = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(f.Buffer->data()), f.Buffer->size(),
                                          &width, &height, nullptr, 1);
    if (data == nullptr) {
        SPDLOG_ERROR("Minimap: Error loading minimap texture {}", stbi_failure_reason());
        return nullptr;
    }
#else
    /* NSO: decoded by the host's raylib (NsoDecodeRgba, nsores.cpp), then reduced to one channel as stbi does for a 1 channel
     * request: gray stays, color is (77 r + 150 g + 29 b) >> 8 (gray comes back as r = g = b, which this leaves unchanged). */
    uint8_t* rgba = NsoDecodeRgba(".png", f.Buffer->data(), f.Buffer->size(), &width, &height);
    if (rgba == nullptr) {
        SPDLOG_ERROR("Minimap: Error loading minimap texture");
        return nullptr;
    }
    uint8_t* data = new uint8_t[(size_t)width * height];
    for (size_t i = 0, n = (size_t)width * height; i < n; i++) {
        data[i] = (uint8_t)((rgba[i * 4] * 77 + rgba[i * 4 + 1] * 150 + rgba[i * 4 + 2] * 29) >> 8);
    }
    delete[] rgba;
#endif
    const size_t pixels = (size_t)width * height, packed = (pixels + 1) / 2;
    uint8_t* out = new uint8_t[packed];
    for (size_t i = 0; i < pixels; i += 2) {
        out[i / 2] = ((data[i] >> 4) << 4) | (i + 1 < pixels ? data[i + 1] >> 4 : 0);
    }
#if defined(NSO_RLGL_STBI)
    stbi_image_free(data);
#else
    delete[] data;
#endif
    map->Texture = { width, height, 1, packed, out };
    return map;
}

std::shared_ptr<Ship::IResource> TrackSectionsXml(Ship::File& f, Init init) {
    auto section = std::make_shared<MK64::TrackSectionsO2RClass>(init);
    for (auto c = Xml(f)->FirstChildElement("Section"); c; c = c->NextSiblingElement("Section")) {
        TrackSections data{};
        data.crc = CRC64(c->Attribute("gfx_path"));
        data.surfaceType = c->IntAttribute("surface");
        data.sectionId = c->IntAttribute("section");
        data.clip = c->IntAttribute("flags");
        data.layer = c->IntAttribute("drawlayer");
        data.location[0] = c->FloatAttribute("x");
        data.location[1] = c->FloatAttribute("y");
        data.location[2] = c->FloatAttribute("z");
        section->TrackSectionsList.push_back(data);
    }
    return section;
}

std::shared_ptr<Ship::IResource> PathsXml(Ship::File& f, Init init) {
    auto paths = std::make_shared<MK64::Paths>(init);
    // the first <TrackWaypoint>, then <TrackPathPoint> siblings, as the old factory read them
    for (auto path = Xml(f)->FirstChildElement("TrackWaypoint"); path; path = path->NextSiblingElement("TrackPathPoint")) {
        std::vector<TrackPathPoint> points;
        for (auto p = path->FirstChildElement("Point"); p; p = p->NextSiblingElement("Point")) {
            points.push_back({ (s16)p->IntAttribute("X"), (s16)p->IntAttribute("Y"), (s16)p->IntAttribute("Z"),
                               (u16)p->IntAttribute("ID") });
        }
        paths->PathObject.push_back({ points, path->IntAttribute("type", 0) });
    }
    return paths;
}
} // namespace

void NsoRegisterImporters(const std::shared_ptr<Ship::ResourceLoader>& loader) {
    auto add = [&](uint32_t format, const char* name, auto type, Parse parse) {
        loader->RegisterResourceFactory(std::make_shared<Importer>(std::move(parse)), format, name,
                                        static_cast<uint32_t>(type), 0);
    };
    const uint32_t bin = RESOURCE_FORMAT_BINARY, xml = RESOURCE_FORMAT_XML;
    add(bin, "AudioBank", SF64::ResourceType::Bank, AudioBank);
    add(bin, "AudioSample", SF64::ResourceType::Sample, AudioSample);
    add(bin, "AudioSequence", SF64::ResourceType::Sequence, AudioSequence);
    add(bin, "Vec3f", SF64::ResourceType::Vec3f, List(&SF64::Vec3fArray::mData, [](Ship::BinaryReader& r) {
            return SF64::Vec3fData{ r.ReadFloat(), r.ReadFloat(), r.ReadFloat() };
        }));
    add(bin, "Vec3s", SF64::ResourceType::Vec3s, List(&SF64::Vec3sArray::mData, [](Ship::BinaryReader& r) {
            return SF64::Vec3sData{ r.ReadInt16(), r.ReadInt16(), r.ReadInt16() };
        }));
    add(bin, "GenericArray", SF64::ResourceType::GenericArray, GenericArray);
    add(bin, "Array", MK64::ResourceType::MK_Array, Array);
    add(bin, "CPU", MK64::ResourceType::CPU, List(&MK64::CPU::CPUList, Raw<CPUBehaviour>));
    add(bin, "CourseVtx", MK64::ResourceType::CourseVertex, List(&MK64::CourseVtxClass::CourseVtxList, Raw<CourseVtxData>));
    add(bin, "TrackSections", MK64::ResourceType::TrackSection,
        List(&MK64::TrackSectionsClass::TrackSectionsList, [](Ship::BinaryReader& r) {
            TrackSections data{};
            data.crc = r.ReadUInt64();
            data.surfaceType = r.ReadUByte();
            data.sectionId = r.ReadUByte();
            data.clip = r.ReadUInt16();
            return data;
        }));
    add(xml, "TrackSections", MK64::ResourceType::TrackSection, TrackSectionsXml);
    add(bin, "Paths", MK64::ResourceType::Paths, List(&MK64::TrackPathPointData::TrackPathPointList, Raw<TrackPathPoint>));
    add(xml, "Paths", MK64::ResourceType::Paths, PathsXml);
    add(bin, "SpawnData", MK64::ResourceType::SpawnData, List(&MK64::ActorSpawn::ActorSpawnDataList, Raw<ActorSpawnData>));
    add(bin, "UnkSpawnData", MK64::ResourceType::UnkSpawnData,
        List(&MK64::UnkActorSpawn::UnkActorSpawnDataList, Raw<UnkActorSpawnData>));
    add(bin, "Minimap", MK64::ResourceType::Minimap, Minimap);
}
#endif
