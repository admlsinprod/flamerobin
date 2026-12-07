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

#include <iostream>
#include <wx/wx.h>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/utils.h>

#include "core/SavedQueryStore.h"

namespace
{
static bool check(bool condition, const char* testName)
{
    if (condition)
        return true;
    std::cerr << testName << " failed.\n";
    return false;
}

static bool writeBytes(const wxString& fileName, const char* data, size_t length)
{
    wxFile file;
    if (!file.Create(fileName, true))
        return false;
    return file.Write(data, length) == length;
}

static wxString sep()
{
    return wxString(wxFileName::GetPathSeparator());
}
}

int main(int argc, char** argv)
{
    wxInitializer initializer(argc, argv);
    if (!initializer.IsOk())
    {
        std::cerr << "Failed to initialize wxWidgets.\n";
        return 1;
    }

    bool ok = true;
    std::cout << "Starting SavedQueryStore tests..." << std::endl;

    // "acao" with c-cedilla and a-tilde, as UTF-8
    const wxString accented(wxString::FromUTF8("SELECT 'a\xC3\xA7\xC3\xA3o' FROM RDB$DATABASE"));

    // Test 1: text decoding
    {
        std::cout << "Test 1: decoding UTF-8, UTF-8 with BOM and Windows-1252..." << std::endl;
        const char utf8[] = "SELECT 'a\xC3\xA7\xC3\xA3o' FROM RDB$DATABASE";
        ok = check(SavedQueryStore::decodeText(utf8, sizeof(utf8) - 1) == accented,
            "UTF-8 text is decoded") && ok;
        const char bom[] = "\xEF\xBB\xBFSELECT 'a\xC3\xA7\xC3\xA3o' FROM RDB$DATABASE";
        ok = check(SavedQueryStore::decodeText(bom, sizeof(bom) - 1) == accented,
            "UTF-8 BOM is skipped") && ok;
        // the same text exported by IBExpert in Windows-1252
        const char cp1252[] = "SELECT 'a\xE7\xE3o' FROM RDB$DATABASE";
        ok = check(SavedQueryStore::decodeText(cp1252, sizeof(cp1252) - 1) == accented,
            "invalid UTF-8 is read as Windows-1252") && ok;
        ok = check(SavedQueryStore::decodeText("", 0).empty(),
            "empty file gives empty text") && ok;
    }

    // Test 2: names
    {
        std::cout << "Test 2: tab names..." << std::endl;
        ok = check(SavedQueryStore::sanitizeName("  a/b:c*d?  ") == "a_b_c_d_",
            "invalid file name characters are replaced") && ok;
        ok = check(SavedQueryStore::sanitizeName("query. ") == "query",
            "trailing dots and spaces are removed") && ok;
        std::vector<wxString> names;
        names.push_back("Query 1");
        names.push_back("query 1 (2)");
        ok = check(SavedQueryStore::uniqueName(names, "QUERY 1") == "QUERY 1 (3)",
            "unique name ignores case") && ok;
        ok = check(SavedQueryStore::uniqueName(names, "Other") == "Other",
            "a free name is kept") && ok;
        ok = check(SavedQueryStore::uniqueName(names, "") == "Query",
            "an empty name gets a default") && ok;
    }

    wxString root(wxFileName::GetTempDir() + sep()
        + wxString::Format("fr_saved_query_test_%lu", wxGetProcessId()));
    wxFileName::Rmdir(root, wxPATH_RMDIR_RECURSIVE);
    wxString dbDir(root + sep() + "queries" + sep() + "7");

    // Test 3: save and load keep text, order and active tab
    {
        std::cout << "Test 3: save and load..." << std::endl;
        SavedQueryStore store(dbDir);
        int active = -1;
        ok = check(store.load(active).empty() && active == 0,
            "a database without saved queries loads no tab") && ok;

        ok = check(store.saveText("Zeta", "select 1 from rdb$database"),
            "first tab is saved") && ok;
        ok = check(store.saveText("Alpha", accented), "second tab is saved") && ok;
        std::vector<wxString> order;
        order.push_back("Zeta");
        order.push_back("Alpha");
        ok = check(store.saveIndex(order, 1), "index is saved") && ok;

        std::vector<SavedQuery> loaded(SavedQueryStore(dbDir).load(active));
        ok = check(loaded.size() == 2, "two tabs are loaded") && ok;
        if (loaded.size() == 2)
        {
            ok = check(loaded[0].name == "Zeta" && loaded[1].name == "Alpha",
                "the order of the index is kept") && ok;
            ok = check(loaded[1].text == accented, "accented text survives") && ok;
        }
        ok = check(active == 1, "the active tab is kept") && ok;

        // the editor text is never lost by a save of an empty tab
        ok = check(store.saveText("Empty", wxEmptyString), "empty tab is saved") && ok;
        ok = check(wxFileExists(store.getFileName("Empty")), "empty tab has a file") && ok;
        ok = check(!wxFileExists(store.getFileName("Empty") + ".tmp"),
            "no temporary file is left") && ok;
    }

    // Test 4: files that are not in the index are loaded after the indexed ones
    {
        std::cout << "Test 4: files copied into the folder..." << std::endl;
        const char cp1252[] = "SELECT 'a\xE7\xE3o' FROM RDB$DATABASE";
        writeBytes(dbDir + sep() + "Copied.sql", cp1252, sizeof(cp1252) - 1);
        int active = -1;
        std::vector<SavedQuery> loaded(SavedQueryStore(dbDir).load(active));
        ok = check(loaded.size() == 4, "copied and empty files are loaded too") && ok;
        if (loaded.size() == 4)
        {
            ok = check(loaded[2].name == "Copied" && loaded[3].name == "Empty",
                "files outside the index come in alphabetical order") && ok;
            ok = check(loaded[2].text == accented,
                "a Windows-1252 file is read with its accents") && ok;
        }
    }

    // Test 5: rename and close
    {
        std::cout << "Test 5: rename and close..." << std::endl;
        SavedQueryStore store(dbDir);
        ok = check(store.rename("Alpha", "Beta"), "tab is renamed") && ok;
        ok = check(wxFileExists(store.getFileName("Beta"))
            && !wxFileExists(store.getFileName("Alpha")), "file follows the rename") && ok;
        ok = check(!store.rename("Beta", "Zeta"), "rename onto another tab is refused") && ok;
        ok = check(wxFileExists(store.getFileName("Zeta")), "the other tab is untouched") && ok;

        ok = check(store.remove("Beta"), "tab is closed") && ok;
        ok = check(!wxFileExists(store.getFileName("Beta")), "closed tab leaves the folder") && ok;
        wxString closed(dbDir + sep() + SavedQueryStore::closedDirName + sep() + "Beta.sql");
        ok = check(wxFileExists(closed), "closed tab is kept in _closed") && ok;
        wxString text;
        ok = check(SavedQueryStore::readTextFile(closed, text) && text == accented,
            "closed tab keeps its text") && ok;

        // closing a tab with the same name again keeps both copies
        ok = check(store.saveText("Beta", "second"), "tab with the same name is saved") && ok;
        ok = check(store.remove("Beta"), "second tab is closed") && ok;
        ok = check(SavedQueryStore::readTextFile(closed, text) && text == accented,
            "the first closed copy is not overwritten") && ok;
    }

    // Test 6: importing a folder (tabs migrated from IBExpert)
    {
        std::cout << "Test 6: import folder..." << std::endl;
        wxString folder(root + sep() + "ibexpert");
        wxFileName::Mkdir(folder, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
        const char cp1252[] = "SELECT 'a\xE7\xE3o' FROM RDB$DATABASE";
        writeBytes(folder + sep() + "Zeta.sql", cp1252, sizeof(cp1252) - 1);
        writeBytes(folder + sep() + "Pedidos.sql", "select 2", 8);
        writeBytes(folder + sep() + "notes.txt", "x", 1);

        std::vector<wxString> names;
        names.push_back("Zeta");
        std::vector<SavedQuery> imported(SavedQueryStore::readFolder(folder, names));
        ok = check(imported.size() == 2, "only .sql files are imported") && ok;
        if (imported.size() == 2)
        {
            ok = check(imported[0].name == "Pedidos", "imported in alphabetical order") && ok;
            ok = check(imported[1].name == "Zeta (2)", "imported name is made unique") && ok;
            ok = check(imported[1].text == accented, "imported text keeps its accents") && ok;
        }
        ok = check(names.size() == 3, "new names are reserved") && ok;
    }

    wxFileName::Rmdir(root, wxPATH_RMDIR_RECURSIVE);

    if (ok)
    {
        std::cout << "All SavedQueryStore tests passed." << std::endl;
        return 0;
    }
    std::cerr << "Some SavedQueryStore tests failed." << std::endl;
    return 1;
}
