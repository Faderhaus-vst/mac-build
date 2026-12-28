#include "PresetFormats.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_cryptography/juce_cryptography.h>

extern "C"
{
    size_t ZSTD_decompress (void* dst, size_t dstCapacity, const void* src, size_t compressedSize);
    unsigned ZSTD_isError (size_t code);
}

using namespace juce;

namespace PresetFormats
{
    namespace
    {
        const StringArray& extensions()
        {
            static const StringArray e { "pbpreset", "SerumPreset", "vstpreset", "vital", "fxp", "fxb", "nksf", "h2p", "phaseplant", "aupreset", "syx" };
            return e;
        }

        //==============================================================================
        // Serum 2: "XferJson\0", Länge (8 Byte), JSON, Größe entpackt (4), Art (4), zstd (CBOR)
        constexpr size_t maxSerumBytes = 64 * 1024 * 1024;

        struct SerumFile { var meta; const uint8* blob = nullptr; size_t blobSize = 0; uint32 rawSize = 0, kind = 0; };

        bool parseSerum (const MemoryBlock& file, SerumFile& out)
        {
            const auto* d = static_cast<const uint8*> (file.getData());
            const auto size = file.getSize();
            if (size < 25 || std::memcmp (d, "XferJson\0", 9) != 0)
                return false;

            const auto jsonSize = ByteOrder::littleEndianInt64 (d + 9);
            if (jsonSize > size - 25)
                return false;

            const auto n = (size_t) jsonSize;
            out.meta = JSON::parse (String::fromUTF8 (reinterpret_cast<const char*> (d + 17), (int) n));
            out.rawSize = ByteOrder::littleEndianInt (d + 17 + n);
            out.kind = ByteOrder::littleEndianInt (d + 21 + n);
            out.blob = d + 25 + n;
            out.blobSize = size - 25 - n;
            return out.meta.isObject();
        }

        /** Ein CBOR-Wert. Zahlen, Texte und Blöcke bleiben als Bytes stehen, damit beim Umbau nichts an Genauigkeit verloren geht. */
        struct Cbor
        {
            enum class Type { raw, text, array, map };
            Type type = Type::raw;
            MemoryBlock bytes;                                  // raw: samt Kopf; text: nur die Zeichen
            std::vector<Cbor> items;                            // array
            std::vector<std::pair<std::string, Cbor>> fields;   // map

            static Cbor text (const char* s)
            {
                Cbor c;
                c.type = Type::text;
                c.bytes.append (s, std::strlen (s));
                return c;
            }
            static Cbor smallInt (uint8 v) { Cbor c; c.bytes.append (&v, 1); return c; }
            static Cbor float32 (float f)
            {
                Cbor c;
                uint32 bits;
                std::memcpy (&bits, &f, 4);
                bits = ByteOrder::swapIfLittleEndian (bits);
                const uint8 head = 0xfa;
                c.bytes.append (&head, 1);
                c.bytes.append (&bits, 4);
                return c;
            }

            bool isText (const char* s) const { return type == Type::text && bytes.getSize() == std::strlen (s) && std::memcmp (bytes.getData(), s, bytes.getSize()) == 0; }

            void remove (std::initializer_list<const char*> names)
            {
                fields.erase (std::remove_if (fields.begin(), fields.end(), [&names] (auto& f)
                {
                    return std::any_of (names.begin(), names.end(), [&f] (const char* n) { return f.first == n; });
                }), fields.end());
            }

            void set (const char* name, Cbor value)
            {
                for (auto& f : fields)
                    if (f.first == name) { f.second = std::move (value); return; }
                fields.emplace_back (name, std::move (value));
            }

            const Cbor* find (const char* name) const
            {
                for (auto& f : fields)
                    if (f.first == name) return &f.second;
                return nullptr;
            }
        };

        struct Reader
        {
            const uint8* d;
            size_t size, pos = 0;
            bool ok = true;

            uint8 byte() { if (pos >= size) { ok = false; return 0; } return d[pos++]; }

            uint64 length (int a)
            {
                if (a < 24) return (uint64) a;
                if (a > 27) { ok = false; return 0; }
                uint64 v = 0;
                for (int i = 0; i < (1 << (a - 24)); ++i) v = (v << 8) | byte();
                return v;
            }

            bool more (bool open, uint64 k, uint64 n)
            {
                if (! ok) return false;
                if (! open) return k < n;
                if (pos < size && d[pos] == 0xff) { ++pos; return false; }
                return pos < size;
            }

            Cbor read (int depth = 0)
            {
                Cbor c;
                const auto start = pos;
                const auto head = byte();
                const int major = head >> 5, a = head & 31;
                if (depth > 40) ok = false;
                if (! ok) return c;

                if (major == 7)                       // Kommazahlen, true/false/null
                {
                    if (a >= 24) length (a);
                    c.bytes.append (d + start, pos - start);
                    return c;
                }

                const bool open = a == 31;
                const auto n = open ? 0 : length (a);
                if (! ok || (open && major < 4)) { ok = false; return c; }

                if (major <= 1)
                    c.bytes.append (d + start, pos - start);
                else if (major == 2 || major == 3)
                {
                    if (n > size - pos) { ok = false; return c; }
                    pos += (size_t) n;
                    if (major == 3) { c.type = Cbor::Type::text; c.bytes.append (d + pos - n, (size_t) n); }
                    else            c.bytes.append (d + start, pos - start);
                }
                else if (major == 4)
                {
                    c.type = Cbor::Type::array;
                    for (uint64 k = 0; more (open, k, n); ++k) c.items.push_back (read (depth + 1));
                }
                else if (major == 5)
                {
                    c.type = Cbor::Type::map;
                    for (uint64 k = 0; more (open, k, n); ++k)
                    {
                        const auto key = read (depth + 1);
                        if (key.type != Cbor::Type::text) { ok = false; break; }
                        c.fields.emplace_back (std::string (static_cast<const char*> (key.bytes.getData()), key.bytes.getSize()), read (depth + 1));
                    }
                }
                else
                    ok = false;
                return c;
            }
        };

        void writeHead (MemoryBlock& out, int major, uint64 n)
        {
            const int bytes = n < 24 ? 0 : n < 256 ? 1 : n < 65536 ? 2 : n <= 0xffffffff ? 4 : 8;
            const auto head = (uint8) ((major << 5) | (bytes == 0 ? (int) n : bytes == 1 ? 24 : bytes == 2 ? 25 : bytes == 4 ? 26 : 27));
            out.append (&head, 1);
            for (int i = bytes; --i >= 0;)
            {
                const auto b = (uint8) (n >> (8 * i));
                out.append (&b, 1);
            }
        }

        void write (MemoryBlock& out, const Cbor& c)
        {
            switch (c.type)
            {
                case Cbor::Type::raw:   out.append (c.bytes.getData(), c.bytes.getSize()); break;
                case Cbor::Type::text:  writeHead (out, 3, c.bytes.getSize()); out.append (c.bytes.getData(), c.bytes.getSize()); break;
                case Cbor::Type::array: writeHead (out, 4, c.items.size()); for (auto& i : c.items) write (out, i); break;
                case Cbor::Type::map:
                    writeHead (out, 5, c.fields.size());
                    for (auto& f : c.fields)
                    {
                        writeHead (out, 3, f.first.size());
                        out.append (f.first.data(), f.first.size());
                        write (out, f.second);
                    }
                    break;
            }
        }

        /** plainParams: "default" steht im Preset für "alles Standard", das Plugin erwartet dort eine leere Liste. */
        void expandDefaults (Cbor& c)
        {
            for (auto& i : c.items) expandDefaults (i);
            for (auto& f : c.fields)
            {
                if (f.first == "plainParams" && f.second.isText ("default"))
                {
                    f.second = {};
                    f.second.type = Cbor::Type::map;
                }
                else
                    expandDefaults (f.second);
            }
        }

        /** Gültiger zstd-Rahmen ohne Verdichtung (Rohblöcke) - so braucht die App nur den Entpacker. */
        MemoryBlock zstdStored (const MemoryBlock& raw)
        {
            MemoryBlock out;
            const uint8 head[] { 0x28, 0xb5, 0x2f, 0xfd, 0xa0 };   // Magic, Größe in 4 Byte, ein Segment
            out.append (head, sizeof (head));
            const auto size = ByteOrder::swapIfBigEndian ((uint32) raw.getSize());
            out.append (&size, 4);

            const auto* d = static_cast<const uint8*> (raw.getData());
            constexpr size_t chunk = 128 * 1024;
            for (size_t pos = 0; pos < raw.getSize(); pos += chunk)
            {
                const auto n = jmin (chunk, raw.getSize() - pos);
                const auto h = (uint32) (n << 3) | (pos + n >= raw.getSize() ? 1u : 0u);
                const uint8 b[] { (uint8) h, (uint8) (h >> 8), (uint8) (h >> 16) };
                out.append (b, 3);
                out.append (d + pos, n);
            }
            return out;
        }

        bool startsWithAndNumber (const std::string& s, const char* prefix)
        {
            const auto n = std::strlen (prefix);
            return s.size() > n && s.compare (0, n, prefix) == 0 && s.find_first_not_of ("0123456789", n) == std::string::npos;
        }
    }

    //==============================================================================
    bool isPreset (const File& f)
    {
        const auto name = f.getFileName();
        return ! name.startsWithChar ('.') && extensions().contains (f.getFileExtension().substring (1), true);
    }

    String wildcards()
    {
        StringArray w;
        for (auto& e : extensions())
            w.add ("*." + e);
        return w.joinIntoString (";");
    }

    Info read (const File& f)
    {
        Info info;
        if (f.hasFileExtension ("pbpreset"))
        {
            // nur das erste Element lesen
            XmlDocument doc (f);
            if (const auto xml = doc.getDocumentElement (true))
            {
                info.category = xml->getStringAttribute ("category");
                info.tags.addTokens (xml->getStringAttribute ("tags"), ",", "");
            }
        }
        else if (f.hasFileExtension ("SerumPreset"))
        {
            FileInputStream in (f);
            uint8 head[17] {};
            if (in.openedOk() && in.read (head, 17) == 17 && std::memcmp (head, "XferJson\0", 9) == 0)
                if (const auto n = ByteOrder::littleEndianInt64 (head + 9); n < 1024 * 1024)
                {
                    MemoryBlock json;
                    in.readIntoMemoryBlock (json, (ssize_t) n);
                    if (const auto meta = JSON::parse (json.toString()); const auto* tags = meta["tags"].getArray())
                        for (auto& t : *tags)
                            info.tags.add (t.toString());
                }
        }
        else if (f.hasFileExtension ("vital") && f.getSize() < 64 * 1024 * 1024)
        {
            // "preset_style":"Bass" steht irgendwo in der einzigen langen Zeile
            const auto text = f.loadFileAsString();
            if (const int i = text.indexOf ("\"preset_style\""); i >= 0)
                info.category = text.substring (i + 14, i + 80).fromFirstOccurrenceOf ("\"", false, false).upToFirstOccurrenceOf ("\"", false, false);
        }

        info.tags.trim();
        info.tags.removeEmptyStrings();
        return info;
    }

    bool canPlay (const File& f)
    {
        return f.hasFileExtension ("pbpreset;SerumPreset;vstpreset;vital");
    }

    MemoryBlock serumState (const MemoryBlock& file, String& error)
    {
        SerumFile s;
        if (! parseSerum (file, s))        { error = "damaged"; return {}; }
        if (s.rawSize > maxSerumBytes)     { error = "damaged"; return {}; }

        MemoryBlock raw (s.rawSize);
        const auto n = ZSTD_decompress (raw.getData(), raw.getSize(), s.blob, s.blobSize);
        if (ZSTD_isError (n) != 0 || n != s.rawSize) { error = "damaged"; return {}; }

        Reader in { static_cast<const uint8*> (raw.getData()), raw.getSize() };
        auto root = in.read();
        if (! in.ok || in.pos != raw.getSize() || root.type != Cbor::Type::map) { error = "damaged"; return {}; }

        // Vom Preset zum Zustand: Angaben und Fensterdaten weg, Kennung dazu
        expandDefaults (root);
        root.remove ({ "ClipPlayer", "Filter", "SerumGUI", "arpBankDisplayName", "clipBankDisplayName", "GranularOsc", "MultiSampleOsc", "Osc", "SpectralOsc", "WTOsc",
                       "fileType", "presetName", "presetAuthor", "presetDescription", "mpeEnabled", "mpeConfig", "mpePitchBendRange" });
        for (auto& [name, value] : root.fields)
        {
            if (startsWithAndNumber (name, "Macro"))    value.remove ({ "name" });
            if (startsWithAndNumber (name, "FXRack"))   value.remove ({ "displayName" });
            if (startsWithAndNumber (name, "MidiClip")) value.remove ({ "displayLength_Beats", "gridWidth_Beats", "gridYOffset_Rows", "laneTabs", "name" });
            if (startsWithAndNumber (name, "Arp") && value.type == Cbor::Type::map && value.find ("activeClip") == nullptr)
                value.set ("activeClip", Cbor::smallInt (0));
        }
        const double version = s.meta.getProperty ("version", 6);
        root.set ("component", Cbor::text ("processor"));
        root.set ("version", Cbor::float32 ((float) version));
        std::sort (root.fields.begin(), root.fields.end(), [] (auto& a, auto& b) { return a.first < b.first; });

        MemoryBlock state;
        write (state, root);
        const auto blob = zstdStored (state);

        auto* o = new DynamicObject();
        const var head (o);
        o->setProperty ("component", "processor");
        o->setProperty ("hash", MD5 (blob).toHexString());
        o->setProperty ("product", "Serum2");
        o->setProperty ("productVersion", s.meta["productVersion"]);
        o->setProperty ("url", "https://xferrecords.com/");
        o->setProperty ("vendor", "Xfer Records");
        o->setProperty ("version", version);
        const auto json = JSON::toString (head, true);

        MemoryBlock out;
        out.append ("XferJson\0", 9);
        const auto jsonSize = ByteOrder::swapIfBigEndian ((uint64) json.getNumBytesAsUTF8());
        out.append (&jsonSize, 8);
        out.append (json.toRawUTF8(), json.getNumBytesAsUTF8());
        const uint32 sizes[] { ByteOrder::swapIfBigEndian ((uint32) state.getSize()), ByteOrder::swapIfBigEndian ((uint32) 2) };
        out.append (sizes, 8);
        out.append (blob.getData(), blob.getSize());
        return out;
    }

    bool toPluginState (const File& f, State& state, String& error)
    {
        MemoryBlock file;
        if (! canPlay (f))                                                { error = "format"; return false; }
        if (f.getSize() > (int64) maxSerumBytes || ! f.loadFileAsData (file)) { error = "unreadable"; return false; }

        if (f.hasFileExtension ("pbpreset"))
        {
            const auto xml = parseXML (file.toString());
            if (xml == nullptr) { error = "damaged"; return false; }
            AudioProcessor::copyXmlToBinary (*xml, state.data);
        }
        else if (f.hasFileExtension ("SerumPreset"))
        {
            state.data = serumState (file, error);
            state.loadsSlowly = true;
        }
        else if (f.hasFileExtension ("vital"))
        {
            state.data = file;
            state.data.append ("\0", 1);
        }
        else
        {
            state.data = file;
            state.isVstPreset = true;
            state.loadsSlowly = true;
        }
        return state.data.getSize() > 0;
    }
}
