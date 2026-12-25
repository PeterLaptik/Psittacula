#include "project_tree_ctrl.h"

#include <wx/imaglist.h>
#include <wx/artprov.h>
#include <wx/filename.h>

#include <filesystem>
#include <vector>
#include <algorithm>
#include <system_error>

namespace fs = std::filesystem;

namespace gui {

namespace {
    // Image list indices (standard wxArtProvider icons for folder / file)
    enum
    {
        kImgFolderClosed = 0,
        kImgFolderOpen,
        kImgFile
    };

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
    // Simple folder / file icons from the platform art provider; good enough
    // for a tree that only ever shows directories and file names.
    wxImageList *images = new wxImageList(16, 16, true, 3);
    images->Add(wxArtProvider::GetBitmap(wxART_FOLDER, wxART_OTHER, wxSize(16, 16)));
    images->Add(wxArtProvider::GetBitmap(wxART_FOLDER_OPEN, wxART_OTHER, wxSize(16, 16)));
    images->Add(wxArtProvider::GetBitmap(wxART_NORMAL_FILE, wxART_OTHER, wxSize(16, 16)));
    AssignImageList(images);

    SetRootPath(root_path);
}

void ProjectTreeCtrl::SetRootPath(const wxString &root_path)
{
    m_root_path = root_path;
    DeleteAllItems();
    PopulateRoot();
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

        if (e.is_dir)
        {
            // Placeholder child (no item data) so the expand arrow shows up
            // without eagerly reading the whole subtree now.
            AppendItem(item, wxEmptyString);
        }
    }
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
