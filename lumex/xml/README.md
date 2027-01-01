# LumexXml for reading and editing XML trees {#lumex_xml}

Use `lumex::xml::document::XmlDocument` to load a document, walk its elements and attributes, edit the tree or select nodes with XPath. The document owns the tree. Keep it alive while using the nodes you find.

## Read a required identifier and an optional revision

This program parses a UTF-8 string in memory. A missing revision gets the application default of `-1`.

```cpp
#include <iostream>

#include "lumex/xml/LumexXml"

int
main ()
{
  lumex::xml::document::XmlDocument document;
  auto const parsed = document.load_string ("<item id=\"7\"/>");
  if (!parsed)
    {
      std::cerr << parsed.description () << " at " << parsed.offset << '\n';
      return 1;
    }

  auto const item = document.child ("item");
  if (!item)
    return 2;
  int const id = item.attribute ("id").as_int (-1);
  int const revision = item.attribute ("revision").as_int (-1);
  if (id != 7 || revision != -1)
    return 3;
  std::cout << "id=" << id << " revision=" << revision << '\n';
}
```

The program prints `id=7 revision=-1`. A missing element or attribute yields an empty handle. Test the handle directly when presence matters. The fallback in `as_int (-1)` applies when the attribute or its value pointer is absent. The conversion accepts a numeric prefix, so `id="7x"` also yields `7`. Validate the entire string from `value ()` if the field requires a strict decimal integer.

## Build and link

The compiled module supports C++11 on Windows and Linux. For an installed package, use `find_package(LumexLib REQUIRED)` and `target_link_libraries(app PRIVATE lumex::xml)`. For a selective build enable `LUMEX_BUILD_XML`, `LUMEX_BUILD_CORE` and the Core modules required by `lumex::math`, `lumex::string_view`, `lumex::unicode` and `lumex::utility`. The XML target links these four dependencies publicly.

On Windows, `LUMEX_BUILD_SHARED_LIBS=OFF` turns off `BUILD_SHARED_LIBS` and selects static linkage for XML. For a shared Windows build, put the matching DLLs beside the executable or on `PATH`. On Linux, `LumexXml` builds as a shared library.

## Choose the input and manage its lifetime

| Input | Operation | Ownership |
| --- | --- | --- |
| Zero-terminated UTF-8 text | `load_string (text)` | The document copies the input up to the first zero. |
| A block of bytes | `load_buffer (data, size)` | The document copies the input. The size is in bytes and encoding detection is automatic by default. |
| Writable storage that the caller keeps | `load_buffer_inplace (data, size)` | Parsing may change the buffer. Keep it alive at the same address and leave it untouched until reset or destruction. |
| Writable storage to transfer | `load_buffer_inplace_own (data, size)` | Use storage compatible with the library's deallocator. Never hand over a stack buffer or storage owned by a string or vector. |

Loading resets the previous tree before parsing. Even a failed reload invalidates old node and attribute handles. To keep the current tree available, load into a separate document and check its parse result and required fields before switching to it. Discard handles to removed nodes and their descendants. Copy text into a `std::string` if it must survive an edit.

Check `parsed.status` for the error category and `parsed.description ()` for a readable message. By default the parser drops malformed UTF-8 bytes from UTF-8 input with no encoding declaration or one naming UTF-8. The reported `offset` counts units in the text the parser saw after conversion and cleanup. It can differ from the original file position.

## Query, edit and save

- Use `child ("item")` for the first matching direct child. To collect matching descendants, use a node-set expression such as `document.select_nodes ("//item[@id]")`. An empty set means no matches. Invalid XPath syntax and a scalar expression passed to `select_nodes` can throw `lumex::xml::xpath::exception::XPathException`.
- To create an item in an empty document, start with `auto node = document.append_child ("item")`. Check the returned node, then the handle from `node.append_attribute ("id")` and the boolean from `set_value ("7")`. Keep other threads from accessing the document during edits.
- For output in memory, pass a `std::ostringstream` to `document.save (stream)` and inspect the stream state. The default output can add an XML declaration. For files, check the boolean from `save_file`. It opens the destination for writing and can truncate existing content. Use wide paths on Windows for filenames outside the active narrow code page.

The [XPath workflow](https://github.com/ViNN280801/LumexLib/blob/f509a52b9c77f0b01f2ea57857d157f318224619/lumex/examples/xml/example_4.cpp) builds a table, saves it, reloads it and selects rows by a numeric attribute. Run it in an empty working directory because it writes and removes `lumex_xml_example_4.xml`.

## Comparison with existing solutions

For a file of section and key preferences, `lumex::settings` provides string lookups and defaults. Use `lumex::xml` to keep repeated elements, attributes and nested structure. An event-based XML reader is a better fit for a single pass over a document too large to keep in memory.

## Strengths and weaknesses

- Direct navigation and XPath work on the same editable tree. A copied input buffer lets the caller reuse its storage immediately.
- The tree costs memory for nodes and attributes even with in-place parsing. Handles borrow that storage, so passing a handle to another component requires an agreement about document lifetime and edits.
- Loading and saving can change whitespace, encoding and the XML declaration. Keep the original bytes separately if exact reproduction matters.
