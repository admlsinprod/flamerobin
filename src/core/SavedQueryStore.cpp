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

#include <wx/wx.h>
#include <wx/datetime.h>
#include <wx/dir.h>
#include <wx/file.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/strconv.h>
#include <wx/tokenzr.h>

#include <algorithm>

#include "core/SavedQueryStore.h"

const wxString SavedQueryStore::indexFileName = "_tabs.txt";
const wxString SavedQueryStore::closedDirName = "_closed";
const wxString SavedQueryStore::extension = "sql";

namespace
{
const size_t maxNameLength = 100;

bool endsWithSeparator(const wxString& path)
{
    return !path.empty()
        && wxFileName::IsPathSeparator(path.GetChar(path.length() - 1));
}

bool lessNoCase(const wxString& one, const wxString& two)
{
    return one.CmpNoCase(two) < 0;
}

// *.sql files of a directory, without the path, in alphabetical order
std::vector<wxString> listSqlFiles(const wxString& directory)
{
    std::vector<wxString> result;
    wxDir dir(directory);
    if (!dir.IsOpened())
        return result;
    wxString fileName;
    bool found = dir.GetFirst(&fileName, "*." + SavedQueryStore::extension,
        wxDIR_FILES);
    while (found)
    {
        result.push_back(fileName);
        found = dir.GetNext(&fileName);
    }
    std::sort(result.begin(), result.end(), lessNoCase);
    return result;
}
}

SavedQueryStore::SavedQueryStore(const wxString& directory)
    : directoryM(directory)
{
    if (!directoryM.empty() && !endsWithSeparator(directoryM))
        directoryM += wxFileName::GetPathSeparator();
}

wxString SavedQueryStore::getFileName(const wxString& name) const
{
    return directoryM + name + "." + extension;
}

wxString SavedQueryStore::getIndexFileName() const
{
    return directoryM + indexFileName;
}

bool SavedQueryStore::ensureDirectory() const
{
    if (wxDirExists(directoryM))
        return true;
    return wxFileName::Mkdir(directoryM, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
}

bool SavedQueryStore::containsName(const std::vector<wxString>& names,
    const wxString& name)
{
    for (const wxString& n : names)
    {
        if (n.CmpNoCase(name) == 0)
            return true;
    }
    return false;
}

std::vector<SavedQuery> SavedQueryStore::load(int& activeIndex) const
{
    std::vector<SavedQuery> result;
    std::vector<wxString> names;
    activeIndex = 0;
    if (!wxDirExists(directoryM))
        return result;

    wxString index;
    if (wxFileExists(getIndexFileName()) && readTextFile(getIndexFileName(), index))
    {
        wxStringTokenizer lines(index, "\r\n", wxTOKEN_STRTOK);
        while (lines.HasMoreTokens())
        {
            wxString line(lines.GetNextToken());
            long value;
            if (line.StartsWith("active=") && line.Mid(7).ToLong(&value))
            {
                activeIndex = int(value);
                continue;
            }
            if (line.empty() || containsName(names, line))
                continue;
            SavedQuery query;
            query.name = line;
            if (wxFileExists(getFileName(line))
                && readTextFile(getFileName(line), query.text))
            {
                names.push_back(line);
                result.push_back(query);
            }
        }
    }

    for (const wxString& fileName : listSqlFiles(directoryM))
    {
        SavedQuery query;
        query.name = wxFileName(fileName).GetName();
        if (query.name.empty() || containsName(names, query.name))
            continue;
        if (readTextFile(directoryM + fileName, query.text))
        {
            names.push_back(query.name);
            result.push_back(query);
        }
    }

    if (activeIndex < 0 || activeIndex >= int(result.size()))
        activeIndex = 0;
    return result;
}

bool SavedQueryStore::saveText(const wxString& name, const wxString& text) const
{
    if (!ensureDirectory())
        return false;
    return writeTextFile(getFileName(name), text);
}

bool SavedQueryStore::saveIndex(const std::vector<wxString>& names,
    int activeIndex) const
{
    if (!ensureDirectory())
        return false;
    wxString index(wxString::Format("active=%d\n", activeIndex));
    for (const wxString& name : names)
        index += name + "\n";
    return writeTextFile(getIndexFileName(), index);
}

bool SavedQueryStore::rename(const wxString& oldName,
    const wxString& newName) const
{
    if (oldName == newName)
        return true;
    wxString oldFile(getFileName(oldName));
    wxString newFile(getFileName(newName));
    // only the case changes: Windows sees the same file
    if (oldName.CmpNoCase(newName) != 0 && wxFileExists(newFile))
        return false;
    if (!wxFileExists(oldFile))
        return true;
    return wxRenameFile(oldFile, newFile, true);
}

bool SavedQueryStore::remove(const wxString& name) const
{
    wxString fileName(getFileName(name));
    if (!wxFileExists(fileName))
        return true;

    wxString closedDir(directoryM + closedDirName
        + wxFileName::GetPathSeparator());
    if (!wxDirExists(closedDir)
        && !wxFileName::Mkdir(closedDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL))
    {
        return false;
    }

    wxString target(closedDir + name + "." + extension);
    if (wxFileExists(target))
    {
        target = closedDir + name + " "
            + wxDateTime::Now().Format("%Y%m%d-%H%M%S") + "." + extension;
    }
    return wxRenameFile(fileName, target, false);
}

std::vector<SavedQuery> SavedQueryStore::readFolder(const wxString& folder,
    std::vector<wxString>& existingNames)
{
    std::vector<SavedQuery> result;
    wxString path(folder);
    if (!path.empty() && !endsWithSeparator(path))
        path += wxFileName::GetPathSeparator();

    for (const wxString& fileName : listSqlFiles(path))
    {
        SavedQuery query;
        if (!readTextFile(path + fileName, query.text))
            continue;
        query.name = uniqueName(existingNames,
            sanitizeName(wxFileName(fileName).GetName()));
        existingNames.push_back(query.name);
        result.push_back(query);
    }
    return result;
}

wxString SavedQueryStore::sanitizeName(const wxString& name)
{
    wxString result;
    for (wxString::const_iterator it = name.begin(); it != name.end(); ++it)
    {
        wxUniChar c = *it;
        if (c.GetValue() < 32 || wxString("\\/:*?\"<>|").Find(c) != wxNOT_FOUND)
            result += '_';
        else
            result += c;
    }
    result.Trim(true).Trim(false);
    // Windows does not keep trailing dots in file names
    while (!result.empty())
    {
        wxUniChar last = result.GetChar(result.length() - 1);
        if (last != '.' && last != ' ')
            break;
        result.RemoveLast();
    }
    if (result.length() > maxNameLength)
        result.Truncate(maxNameLength);
    return result;
}

wxString SavedQueryStore::uniqueName(const std::vector<wxString>& existing,
    const wxString& base)
{
    wxString root(base.empty() ? wxString("Query") : base);
    wxString candidate(root);
    for (int n = 2; containsName(existing, candidate); ++n)
        candidate = wxString::Format("%s (%d)", root.c_str(), n);
    return candidate;
}

wxString SavedQueryStore::decodeText(const char* data, size_t length)
{
    if (length >= 3 && (unsigned char)data[0] == 0xEF
        && (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF)
    {
        data += 3;
        length -= 3;
    }
    if (length == 0)
        return wxEmptyString;

    wxString text(wxString::FromUTF8(data, length));
    if (!text.empty())
        return text;
    wxCSConv cp1252(wxFONTENCODING_CP1252);
    return wxString(data, cp1252, length);
}

bool SavedQueryStore::readTextFile(const wxString& fileName, wxString& text)
{
    wxFile file(fileName, wxFile::read);
    if (!file.IsOpened())
        return false;
    wxFileOffset length = file.Length();
    if (length < 0)
        return false;
    std::vector<char> buffer(size_t(length) + 1, 0);
    if (length > 0 && file.Read(buffer.data(), size_t(length)) != length)
        return false;
    text = decodeText(buffer.data(), size_t(length));
    return true;
}

bool SavedQueryStore::writeTextFile(const wxString& fileName,
    const wxString& text)
{
    // write to a temporary file first, so a failure never leaves the saved
    // query half written
    wxString tempName(fileName + ".tmp");
    {
        wxFile file;
        if (!file.Create(tempName, true))
            return false;
        wxScopedCharBuffer utf8(text.utf8_str());
        if (utf8.length() > 0 && !file.Write(utf8.data(), utf8.length()))
        {
            file.Close();
            wxRemoveFile(tempName);
            return false;
        }
        if (!file.Close())
            return false;
    }
    return wxRenameFile(tempName, fileName, true);
}
