#include "project_tree_ctrl.h"

#include <wx/imaglist.h>
#include <wx/artprov.h>
#include <wx/filename.h>
#include <wx/dcmemory.h>
#include <wx/bmpbndl.h>

#include <filesystem>
#include <vector>
#include <algorithm>
#include <functional>
#include <system_error>
#include <cctype>
#include <cwctype>

namespace fs = std::filesystem;

namespace gui {

namespace {
    // Image list indices (standard wxArtProvider icons for folder / file,
    // plus green-check versions of the file icon for "active" marking)
    enum
    {
        kImgFolderClosed = 0,
        kImgFolderOpen,
        kImgFile,
        kImgFileChecked
    };

    // Draws a 16x16 image: the source bitmap in the top-left corner and a
    // small green check mark ("v") in the bottom-right corner on top of it.
    wxBitmap MakeCheckedBitmap(const wxBitmap &source)
    {
        const int size = source.GetLogicalWidth();
        wxMemoryDC mdc;

        wxBitmap result(size, size, mdc);
        mdc.SelectObject(result);

        // Transparent background so the tree's own backdrop shows through
        mdc.SetBackground(*wxTRANSPARENT_BRUSH);
        mdc.Clear();

        if (source.IsOk())
            mdc.DrawBitmap(source, 0, 0, true);

        // A chunky "v" in the bottom-right corner, drawn in three strokes
        const wxColour green(0, 140, 0);
        mdc.SetPen(wxPen(green, 2));
        mdc.SetBrush(wxNullBrush);

        const int x1 = size - 6;
        const int y1 = size - 4;
        const int x2 = size - 4;
        const int y2 = size - 7;
        const int x3 = size - 1;
        const int y3 = size - 11;

        mdc.DrawLine(x1, y1, x2, y2);
        mdc.DrawLine(x2, y2, x3, y3);

        // Thicken: the same strokes shifted 1 px left make a ~3px-wide v
        mdc.DrawLine(x1 - 1, y1, x2 - 1, y2);
        mdc.DrawLine(x2 - 1, y2, x3 - 1, y3);

        mdc.SelectObject(wxNullBitmap);
        return result;
    }

    bool IsDummyNode(wxTreeCtrl *tree, const wxTreeItemId &item)
    {
        // A lazily-populated, not-yet-expanded directory has exactly one
        // child with no item data: our placeholder.
        if (!tree->ItemHasChildren(item))
            return false;

        wxTreeItemIdValue cookie;
        wxTreeItemId first_child = tree->GetFirstChild(item, cookie);
        return first_child.IsOk() && tree->GetItemData(first_child) == nullptr;
    }

    // Case-insensitive ASCII (and UTF-16 code-unit) fold, mirroring the
    // byte-wise ::tolower convention used by the engine's IsInWorkDir():
    // "GPT.txt" and "gpt.txt" name the same file on Windows' case-insensitive
    // filesystem, so a mark set under either spelling must match.
    std::wstring FoldCaseAscii(std::wstring s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
            [](wchar_t c) { return static_cast<wchar_t>(::towlower(c)); });
        return s;
    }
}

/// Per-item payload: the full path and whether the item is a directory.
class ProjectTreeCtrl::ItemData : public wxTreeItemData
{
    public:
        ItemData(const wxString &full_path, bool is_dir)
            : m_full_path(full_path), m_is_dir(is_dir)
        { }

        const wxString& GetFullPath() const { return m_full_path; }
        bool IsDir() const { return m_is_dir; }

    private:
        wxString m_full_path;
        bool m_is_dir;
};

wxBEGIN_EVENT_TABLE(ProjectTreeCtrl, wxTreeCtrl)
    EVT_TREE_ITEM_EXPANDING(wxID_ANY, ProjectTreeCtrl::OnItemExpanding)
wxEND_EVENT_TABLE()

ProjectTreeCtrl::ProjectTreeCtrl(wxWindow *parent, wxWindowID id, const wxString &root_path)
    : wxTreeCtrl(parent, id, wxDefaultPosition, wxDefaultSize,
        wxTR_HAS_BUTTONS | wxTR_LINES_AT_ROOT | wxTR_SINGLE)
{
    // The root item (the project folder itself) is intentionally kept
    // visible (no wxTR_HIDE_ROOT): it is the single top-level node, labeled
    // with the project folder name, with no parent/outer-directory item
    // above it to navigate into.
    // Simple folder / file icons from the platform art provider, plus a
    // green-check variant of the file icon used to badge "active" entries;
    // good enough for a tree that only ever shows directories and file names.
    wxBitmap file_icon = wxArtProvider::GetBitmap(wxART_NORMAL_FILE, wxART_OTHER, wxSize(16, 16));
    wxImageList *images = new wxImageList(16, 16, true, 4);
    images->Add(wxArtProvider::GetBitmap(wxART_FOLDER, wxART_OTHER, wxSize(16, 16)));
    images->Add(wxArtProvider::GetBitmap(wxART_FOLDER_OPEN, wxART_OTHER, wxSize(16, 16)));
    images->Add(file_icon);
    images->Add(MakeCheckedBitmap(file_icon));
    AssignImageList(images);

    SetRootPath(root_path);
}

std::wstring ProjectTreeCtrl::MakePathKey(const wxString &path)
{
    if (path.IsEmpty())
        return {};

    // lexically_normal() collapses any mix of '/' and the platform
    // separator into canonical native separators (pure lexical work - no
    // disk access), so "dir/file.txt" and "dir\\file.txt" produce
    // identical keys on Windows.
    return FoldCaseAscii(fs::path(path.ToStdWstring()).lexically_normal().wstring());
}

void ProjectTreeCtrl::SetRootPath(const wxString &root_path)
{
    m_root_path = root_path;
    DeleteAllItems();
    PopulateRoot();
}

void ProjectTreeCtrl::Rescan()
{
    // Same machinery as re-rooting, keeping the current root: the whole
    // tree is discarded and re-read from disk (deeper levels re-populate
    // lazily on the next expansion, as usual).
    SetRootPath(m_root_path);
}

void ProjectTreeCtrl::PopulateRoot()
{
    if (m_root_path.IsEmpty())
        return;

    // The tree's invisible root IS the project folder: there is no item
    // above it representing a parent / drive / "This PC" the user could
    // navigate to.
    wxFileName fn(m_root_path);
    wxString label = fn.GetFullName();
    if (label.IsEmpty())
        label = m_root_path; // e.g. a drive root such as "C:\"

    wxTreeItemId root = AddRoot(label, kImgFolderClosed, kImgFolderOpen,
        new ItemData(m_root_path, true));

    PopulateChildren(root, m_root_path);
    Expand(root);
}

void ProjectTreeCtrl::PopulateChildren(const wxTreeItemId &parent_item, const wxString &parent_path)
{
    DeleteChildren(parent_item);

    std::error_code ec;
    fs::directory_entry dir(fs::path(parent_path.ToStdWstring()), ec);
    if (ec || !dir.exists() || !dir.is_directory())
        return;

    struct Entry
    {
        wxString name;
        wxString full_path;
        bool is_dir;
    };
    std::vector<Entry> entries;

    for (const auto &de : fs::directory_iterator(dir.path(), fs::directory_options::skip_permission_denied, ec))
    {
        if (ec)
            break;

        Entry e;
        e.name = wxString(de.path().filename().wstring());
        e.full_path = wxString(de.path().wstring());
        e.is_dir = de.is_directory();
        entries.push_back(std::move(e));
    }

    // Directories first, then files; alphabetical (case-insensitive) within each group
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        if (a.is_dir != b.is_dir)
            return a.is_dir; // directories first
        return a.name.CmpNoCase(b.name) < 0;
    });

    for (const auto &e : entries)
    {
        wxTreeItemId item = AppendItem(
            parent_item,
            e.name,
            e.is_dir ? kImgFolderClosed : kImgFile,
            e.is_dir ? kImgFolderOpen : kImgFile,
            new ItemData(e.full_path, e.is_dir)
        );
        ApplyImage(item);

        if (e.is_dir)
        {
            // Placeholder child (no item data) so the expand arrow shows up
            // without eagerly reading the whole subtree now.
            AppendItem(item, wxEmptyString);
        }
    }
}

void ProjectTreeCtrl::ApplyImage(const wxTreeItemId &item)
{
    auto *data = dynamic_cast<ItemData *>(GetItemData(item));
    if (!data)
        return;

    // Compare canonical keys, never raw strings: item paths come from the
    // tree's root string (which can carry '/' from GetModelsDir() etc.)
    // while mark paths come from WorkingDir listings (backslash form), and
    // Windows names files case-insensitively.
    const std::wstring key = MakePathKey(data->GetFullPath());
    const bool marked = std::find(
        m_marked_keys.begin(), m_marked_keys.end(), key) != m_marked_keys.end();

    if (data->IsDir())
    {
        SetItemImage(item, kImgFolderClosed, wxTreeItemIcon_Normal);
        SetItemImage(item, kImgFolderOpen, wxTreeItemIcon_Expanded);
    }
    else
    {
        const int image = marked ? kImgFileChecked : kImgFile;
        SetItemImage(item, image, wxTreeItemIcon_Normal);
        SetItemImage(item, image, wxTreeItemIcon_Selected);
    }
}

void ProjectTreeCtrl::SetMarkedPaths(const std::vector<wxString> &paths)
{
    if (m_marked_paths == paths)
        return;

    m_marked_paths = paths;

    // Keep the comparison keys in lockstep with the raw list: one
    // normalization per mark, none per tree item
    m_marked_keys.clear();
    m_marked_keys.reserve(paths.size());
    for (const wxString &path : paths)
        m_marked_keys.push_back(MakePathKey(path));

    // Full refresh: re-apply images to the root and to every already
    // materialized (visible or expanded) item recursively. Unexpanded
    // directories hold only the plain placeholder child, which carries
    // no item data and is skipped by the ApplyImage() guard.
    wxTreeItemId root = GetRootItem();
    if (!root.IsOk())
        return;

    // Recursive visitor over the materialized tree
    std::function<void(const wxTreeItemId &)> visit =
        [&](const wxTreeItemId &parent)
    {
        if (GetItemData(parent))
            ApplyImage(parent);

        wxTreeItemIdValue cookie;
        for (wxTreeItemId child = GetFirstChild(parent, cookie);
             child.IsOk();
             child = GetNextChild(parent, cookie))
        {
            visit(child);
        }
    };

    visit(root);
}

void ProjectTreeCtrl::OnItemExpanding(wxTreeEvent &event)
{
    wxTreeItemId item = event.GetItem();
    if (!IsDummyNode(this, item))
        return;

    auto *data = dynamic_cast<ItemData *>(GetItemData(item));
    wxString path = data ? data->GetFullPath() : m_root_path;

    PopulateChildren(item, path);
}

wxString ProjectTreeCtrl::GetSelectedPath() const
{
    return GetItemPath(GetSelection());
}

wxString ProjectTreeCtrl::GetItemPath(const wxTreeItemId &item) const
{
    if (!item.IsOk())
        return wxEmptyString;

    auto *data = dynamic_cast<ItemData *>(GetItemData(item));
    return data ? data->GetFullPath() : wxEmptyString;
}

bool ProjectTreeCtrl::IsItemDir(const wxTreeItemId &item) const
{
    if (!item.IsOk())
        return false;

    auto *data = dynamic_cast<ItemData *>(GetItemData(item));
    return data && data->IsDir();
}

} // namespace gui
