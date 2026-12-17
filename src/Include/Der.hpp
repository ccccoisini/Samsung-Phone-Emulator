#pragma once

#include "Types.hpp"

namespace Der
{
    static constexpr Types::U8 BOOLEAN = 0x01;
    static constexpr Types::U8 INTEGER = 0x02;
    static constexpr Types::U8 BIT_STRING = 0x03;
    static constexpr Types::U8 OCTET_STRING = 0x04;
    static constexpr Types::U8 NULL_VALUE = 0x05;
    static constexpr Types::U8 OBJECT_IDENTIFIER = 0x06;
    static constexpr Types::U8 ENUMERATED = 0x0A;
    static constexpr Types::U8 UTF8_STRING = 0x0C;
    static constexpr Types::U8 PRINTABLE_STRING = 0x13;
    static constexpr Types::U8 UTC_TIME = 0x17;
    static constexpr Types::U8 GENERALIZED_TIME = 0x18;
    static constexpr Types::U8 SEQUENCE = 0x30;
    static constexpr Types::U8 SET = 0x31;

    static constexpr Types::U8 CLASS_UNIVERSAL = 0x00;
    static constexpr Types::U8 CLASS_CONTEXT = 0x80;
    static constexpr Types::U8 CLASS_MASK = 0xC0;
    static constexpr Types::U8 CONSTRUCTED = 0x20;
    static constexpr Types::U8 SHORT_TAG_MASK = 0x1F;
    static constexpr Types::U32 SHORT_TAG_LIMIT = 30;

    static constexpr Types::U32 MAX_DEPTH = 16;
    static constexpr Types::U32 MAX_HEADER_BYTES = 12;
    static constexpr Types::U32 MAX_SET_ELEMENTS = 64;
    static constexpr Types::U32 MAX_OID_BYTES = 32;

    struct Writer
    {
        Types::U8* buffer;
        Types::U32 capacity;
        Types::U32 length;
        Types::U32 depth;
        Types::U32 starts[MAX_DEPTH];
        Types::U8 classes[MAX_DEPTH];
        Types::U32 numbers[MAX_DEPTH];
        bool sortChildren[MAX_DEPTH];
        bool failed;
    };

    struct Element
    {
        Types::U8 tagClass;
        bool constructed;
        Types::U32 number;
        const Types::U8* content;
        Types::U32 length;
        const Types::U8* encoded;
        Types::U32 encodedLength;
    };

    struct Cursor
    {
        const Types::U8* data;
        Types::U32 length;
        Types::U32 offset;
    };

    void Init(Writer& writer, Types::U8* buffer, Types::U32 capacity);
    bool Ok(const Writer& writer);

    bool Begin(Writer& writer, Types::U8 tag);
    bool BeginSetOf(Writer& writer);
    bool BeginContext(Writer& writer, Types::U32 number);
    bool End(Writer& writer);

    bool Raw(Writer& writer, const Types::U8* data, Types::U32 length);
    bool Primitive(Writer& writer, Types::U8 tag, const Types::U8* data, Types::U32 length);
    bool ContextPrimitive(Writer& writer, Types::U32 number, const Types::U8* data, Types::U32 length);
    bool Integer(Writer& writer, Types::I64 value);
    bool UnsignedInteger(Writer& writer, const Types::U8* bigEndian, Types::U32 length);
    bool Enumerated(Writer& writer, Types::I64 value);
    bool Boolean(Writer& writer, bool value);
    bool Null(Writer& writer);
    bool Oid(Writer& writer, const char* dotted);
    bool BitString(Writer& writer, const Types::U8* data, Types::U32 length);
    bool OctetString(Writer& writer, const Types::U8* data, Types::U32 length);
    bool Utf8String(Writer& writer, const char* text);
    bool PrintableString(Writer& writer, const char* text);
    bool Time(Writer& writer, Types::I64 unixSeconds);

    Types::U32 EncodeOid(const char* dotted, Types::U8* output, Types::U32 capacity);

    void Open(Cursor& cursor, const Types::U8* data, Types::U32 length);
    bool AtEnd(const Cursor& cursor);
    bool Next(Cursor& cursor, Element& element);
    bool Peek(const Cursor& cursor, Element& element);
    bool Enter(const Element& element, Cursor& cursor);
    bool IsUniversal(const Element& element, Types::U8 tag);
    bool IsContext(const Element& element, Types::U32 number);

    bool ReadInteger(const Element& element, Types::I64& value);
    bool ReadUnsigned(const Element& element, const Types::U8*& bytes, Types::U32& length);
    bool ReadBoolean(const Element& element, bool& value);
    bool ReadBitString(const Element& element, const Types::U8*& bytes, Types::U32& length);
    bool OidEquals(const Element& element, const char* dotted);
}
