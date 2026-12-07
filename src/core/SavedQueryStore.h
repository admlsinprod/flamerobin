/*
  Copyright (c) 2004-2026 The FlameRobin Development Team

  Permission is hereby granted, free of charge, to any person obtaining
  a copy of this software and associated documentation files (the
  "Software"), to deal in the Software without restriction, including
  without limitation the rights to use, copy, modify, merge, publish,
  distribute, sublicense, and/or sell copies of the Software, and to
  permit persons to whom the Software is furnished to do so, subject to
  the following conditions:

  The above copyright notice and this permission notice shall be included
  in all copies or substantial portions of the Software.

  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
  EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
  MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
  IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
  CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
  TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
  SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#ifndef FR_SAVEDQUERYSTORE_H
#define FR_SAVEDQUERYSTORE_H

#include <wx/string.h>

#include <vector>

// One saved query of a database: a tab of the SQL editor.
struct SavedQuery
{
    wxString name;
    wxString text;
};

// Keeps the SQL editor tabs of one database on disk.
//
// Every tab is a "<name>.sql" file (UTF-8) inside the directory of the
// database (<user home>/queries/<database id>/). The order of the tabs and
// the active one are kept in the index file "_tabs.txt". Files that are not
// in the index (copied by hand, for example) are loaded after the indexed
// ones, in alphabetical order. A closed tab is not deleted: its file is moved
// to the "_closed" subdirectory, so it can still be recovered.
class SavedQueryStore
{
public:
    explicit SavedQueryStore(const wxString& directory);

    const wxString& getDirectory() const { return directoryM; }
    wxString getFileName(const wxString& name) const;

    // Creates the directory if needed.
    bool ensureDirectory() const;

    std::vector<SavedQuery> load(int& activeIndex) const;
    bool saveText(const wxString& name, const wxString& text) const;
    bool saveIndex(const std::vector<wxString>& names, int activeIndex) const;
    bool rename(const wxString& oldName, const wxString& newName) const;
    bool remove(const wxString& name) const;

    // Reads all *.sql files of a folder (not recursive), in alphabetical
    // order. The names are made unique against "existingNames", which gets
    // the new names appended.
    static std::vector<SavedQuery> readFolder(const wxString& folder,
        std::vector<wxString>& existingNames);

    // Removes the characters a file name can't have and trims the result.
    static wxString sanitizeName(const wxString& name);
    // "base", "base (2)", "base (3)"... the first one not in "existing"
    // (case insensitive, as on Windows).
    static wxString uniqueName(const std::vector<wxString>& existing,
        const wxString& base);
    // UTF-8 (with or without BOM); anything that is not valid UTF-8 is read
    // as Windows-1252, the encoding of the files exported by IBExpert.
    static wxString decodeText(const char* data, size_t length);
    static bool readTextFile(const wxString& fileName, wxString& text);

    static const wxString indexFileName;
    static const wxString closedDirName;
    static const wxString extension;
private:
    wxString directoryM;
    wxString getIndexFileName() const;
    static bool writeTextFile(const wxString& fileName, const wxString& text);
    static bool containsName(const std::vector<wxString>& names,
        const wxString& name);
};

#endif // FR_SAVEDQUERYSTORE_H
