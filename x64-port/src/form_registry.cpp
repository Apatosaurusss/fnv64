#include "form_registry.hpp"

#include "form_flags.hpp"
#include "form_type.hpp"

namespace
{
std::string folded(std::string_view text)
{
    std::string result(text);
    for (char& c : result)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return result;
}
} // namespace

FormHandle FormRegistry::create(FormId id, std::uint8_t formType, std::uint32_t flags, std::size_t bytes,
                                FormArena::Factory factory, void* user)
{
    if (id == 0 || !factory || store_.find(id))
        return kInvalidHandle;

    FormBase* form = arena_.create(bytes, factory, user);
    if (!form)
        return kInvalidHandle;
    form->set_form_id(id);
    form->set_form_type(formType);
    form->set_form_flags(flags);
    return store_.add(id, formType, flags, form);
}

bool FormRegistry::override_form(FormHandle handle, std::uint8_t formType, std::uint32_t flags,
                                 const FormOverride& ops, void* user)
{
    FormBase* form = get(handle);
    if (!form)
        return false;
    // ConstructObject refuses a differing type before it touches the old object.
    if (form->form_type() != formType)
        return false;

    if (ops.clear)
        ops.clear(form);
    if (ops.reload)
        ops.reload(form, user);

    form->set_form_flags(flags);
    return store_.set_flags(handle, flags);
}

bool FormRegistry::reconstruct(FormHandle handle, std::uint8_t formType, std::uint32_t flags, std::size_t bytes,
                               FormArena::Factory factory, void* user)
{
    FormBase* form = get(handle);
    if (!form || form->form_type() != formType || !factory)
        return false;
    if (!matches_index(handle) || bytes < sizeof(FormBase) || bytes > arena_.bytes_of(form))
        return false;
    const FormId id = form->form_id();
    const std::uint8_t source0 = form->source_file(0);
    const std::uint8_t source1 = form->source_file(1);

    FormBase* replacement = arena_.reconstruct(form, bytes, factory, user);
    if (!replacement)
    {
        // The old object is gone; retire the handle and its editor-ID alias rather than dangle. Only erase the
        // forward key if it still points at this handle: a duplicate claim may have moved it to another form.
        store_.remove(handle);
        if (const auto existing = editorIdByHandle_.find(handle); existing != editorIdByHandle_.end())
        {
            const auto forward = editorIds_.find(existing->second);
            if (forward != editorIds_.end() && forward->second == handle)
                editorIds_.erase(forward);
            editorIdByHandle_.erase(existing);
        }
        return false;
    }
    replacement->set_form_id(id);
    replacement->set_form_type(formType);
    replacement->set_form_flags(flags);
    replacement->set_source_file(0, source0);
    replacement->set_source_file(1, source1);
    // The id already exists, so add() rewrites the slot in place and returns the same handle.
    return store_.add(id, formType, flags, replacement) == handle;
}

bool FormRegistry::queue_delete(FormHandle handle)
{
    FormBase* form = get(handle);
    if (!form)
        return false;

    form->set_form_id(0);              // SetFormID(0): RemoveKey, RemoveIDFromDataHandler, iFormID = 0
    if (!store_.remove(handle))
        return false;
    // DeleteForm also clears the editor ID, which removes the ms_pEditorIDMap entry.
    if (const auto existing = editorIdByHandle_.find(handle); existing != editorIdByHandle_.end())
    {
        editorIds_.erase(existing->second);
        editorIdByHandle_.erase(existing);
    }
    // The form itself survives until the deferred list is flushed, which is what lets a caller keep a pointer to it
    // for the rest of the frame.
    deferred_.push_back(form);
    return true;
}

std::size_t FormRegistry::flush_deletions()
{
    const std::size_t count = deferred_.size();
    for (FormBase* form : deferred_)
        arena_.destroy(form);          // deleting destructor, then Deallocate
    deferred_.clear();
    return count;
}

bool FormRegistry::destroy(FormHandle handle)
{
    if (!queue_delete(handle))
        return false;
    flush_deletions();
    return true;
}

bool FormRegistry::destroy_by_id(FormId id)
{
    const auto handle = store_.find(id);
    return handle ? destroy(*handle) : false;
}

FormBase* FormRegistry::get(FormHandle handle) const
{
    return static_cast<FormBase*>(store_.get(handle));
}

FormBase* FormRegistry::find(FormId id) const
{
    const auto handle = store_.find(id);
    return handle ? get(*handle) : nullptr;
}

FormBase* FormRegistry::find_bound_object(FormId id) const
{
    FormBase* form = find(id);
    return form && form_type::is_bound_object(form->form_type()) ? form : nullptr;
}

std::optional<FormHandle> FormRegistry::handle_of(FormId id) const
{
    return store_.find(id);
}

bool FormRegistry::rename(FormHandle handle, FormId newId)
{
    FormBase* form = get(handle);
    if (!form)
        return false;
    form->set_form_id(newId);
    return store_.rename(handle, newId);
}

bool FormRegistry::set_flags(FormHandle handle, std::uint32_t flags)
{
    FormBase* form = get(handle);
    if (!form)
        return false;
    form->set_form_flags(flags);
    return store_.set_flags(handle, flags);
}

bool FormRegistry::mark_deleted(FormHandle handle)
{
    FormBase* form = get(handle);
    if (!form)
        return false;
    const std::uint32_t flags = form->form_flags() | form_flags::bit(form_flags::Flag::Deleted);
    return set_flags(handle, flags);
}

bool FormRegistry::set_editor_id(FormHandle handle, std::string_view editorId)
{
    if (!get(handle))
        return false;
    if (const auto existing = editorIdByHandle_.find(handle); existing != editorIdByHandle_.end())
    {
        editorIds_.erase(existing->second);
        editorIdByHandle_.erase(existing);
    }
    if (editorId.empty())
        return true;
    const auto key = folded(editorId);
    editorIds_[key] = handle;          // last form to claim a string wins, as the map's SetAt does
    editorIdByHandle_[handle] = key;
    return true;
}

FormBase* FormRegistry::find_by_editor_id(std::string_view editorId) const
{
    if (editorId.empty())
        return nullptr;
    const auto found = editorIds_.find(folded(editorId));
    return found == editorIds_.end() ? nullptr : get(found->second);
}

bool FormRegistry::matches_index(FormHandle handle) const
{
    const FormBase* form = get(handle);
    if (!form || form->form_id() == 0)
        return false;
    const auto stored = store_.find(form->form_id());
    if (!stored || *stored != handle)
        return false;
    const auto type = store_.type(handle);
    return type && *type == form->form_type() && store_.flags_of(handle) == form->form_flags();
}
