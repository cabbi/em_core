#ifndef __EM_TAG_ATTRIBUTES_H__
#define __EM_TAG_ATTRIBUTES_H__

#include "em_defs.h"

#ifdef EM_STD_LIB // Need standard library

#include <type_traits>
#include <utility>

#include "em_log.h"
#include "em_string.h"
#include "em_json_writer.h"
#include "em_tag.h"

// Max length of the attributes JSON of a single tag
#ifndef EM_TAG_ATTRIBUTES_MAX_LEN
    #define EM_TAG_ATTRIBUTES_MAX_LEN 300
#endif

// Builder of the optional tag attributes: app specific keys (no predefined names) with
// string, bool, integer or real values, translated into a JSON object.
//
// Example:
//     EmTagAttributes().add("group", "Overview")
//                      .add("selected", true)
//                      .add("name", "ReadTemp.")
//                      .add("uom", "°C")
// produces: {"group":"Overview","selected":true,"name":"ReadTemp.","uom":"°C"}
//
// NOTE: the JSON is built in a fixed buffer (no heap): if an attribute does not fit
//       (see EM_TAG_ATTRIBUTES_MAX_LEN) or a key is empty, 'toJson' returns nullptr
//       so a tag never gets incomplete attributes.
class EmTagAttributes {
public:
    EmTagAttributes() : m_writer(m_json) {
        m_writer.beginObject();
    }

    // Not copyable/movable: the writer references the internal buffer
    EmTagAttributes(const EmTagAttributes&) = delete;
    EmTagAttributes(EmTagAttributes&&) = delete;
    EmTagAttributes& operator=(const EmTagAttributes&) = delete;
    EmTagAttributes& operator=(EmTagAttributes&&) = delete;

    EmTagAttributes& add(const char* key, const char* value) {
        m_writer.addString(key, value);
        return *this;
    }

    EmTagAttributes& add(const char* key, const EmStringBase& value) {
        m_writer.addString(key, value);
        return *this;
    }

    EmTagAttributes& add(const char* key, bool value) {
        m_writer.addBool(key, value);
        return *this;
    }

    // Integer values (bool excluded, see above)
    template<typename T,
             typename std::enable_if<std::is_integral<T>::value &&
                                     !std::is_same<T, bool>::value, int>::type = 0>
    EmTagAttributes& add(const char* key, T value) {
        m_writer.addInt(key, value);
        return *this;
    }

    // Real values
    template<typename T,
             typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    EmTagAttributes& add(const char* key, T value) {
        m_writer.addReal(key, value);
        return *this;
    }

    // Null value
    EmTagAttributes& addNull(const char* key) {
        m_writer.addNull(key);
        return *this;
    }

    // Opens a nested object: attributes added next go into it, until 'end' is called.
    // Example: .beginObject("values").beginObject("Off").add("value", 1).end().end()
    EmTagAttributes& beginObject(const char* key) {
        m_writer.beginObject(key);
        return *this;
    }

    // Closes the last opened nested object
    EmTagAttributes& end() {
        m_writer.end();
        return *this;
    }

    // True if any attribute could not be added (e.g. JSON too long, empty key)
    bool hasError() const {
        return m_writer.hasError();
    }

    // Returns the attributes JSON object, nullptr on error.
    // NOTE: the JSON gets closed, no more attributes can be added after this call.
    const char* toJson() const {
        m_writer.finalize();
        return m_writer.hasError() ? nullptr : m_json.c_str();
    }

private:
    mutable EmString<EM_TAG_ATTRIBUTES_MAX_LEN> m_json;
    mutable EmJsonWriter m_writer;
};


// Wraps any tag class adding the attributes as first constructor argument, all the other
// arguments are forwarded to the wrapped tag class constructor.
//
// Example:
//     inline EmAttrTag<On443Tag> currentTemp(
//         EmTagAttributes().add("group", "Overview").add("uom", "°C"),
//         "v_t_read", (EmRealType)0.0, EmSyncFlags::canRead, historyTagsGroup);
template<class TagT>
class EmAttrTag: public TagT {
    static_assert(std::is_base_of<EmTagBase, TagT>::value, "EmAttrTag: TagT must be a tag class!");
public:
    template<typename... Args>
    EmAttrTag(const EmTagAttributes& attributes, Args&&... args)
     : TagT(std::forward<Args>(args)...) {
        const char* json = attributes.toJson();
        if (json == nullptr || !this->setAttributes(json)) {
            // NOTE: logs might not be available yet (global tags are built before 'setup')
            logError<80>("EmAttrTag", "'%s': invalid attributes (too long?)", this->getId());
        }
    }
};

#endif // EM_STD_LIB

#endif // __EM_TAG_ATTRIBUTES_H__
