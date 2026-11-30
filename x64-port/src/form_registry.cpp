#include "form_registry.hpp"

FormHandle FormRegistry::create(FormId id, std::uint8_t formType, std::uint32_t flags, std::size_t bytes,
                                FormArena::Factory factory, void* user)
{
    if (id == 0 || !factory)
        return kInvalidHandle;

    // Construct first, so a failure leaves the displaced form untouched.
    FormBase* replacement = arena_.create(bytes, factory, user);
    if (!replacement)
        return kInvalidHandle;
    replacement->set_form_id(id);
    replacement->set_form_type(formType);
    replacement->set_form_flags(flags);

    FormBase* displaced = find(id);
    const FormHandle handle = store_.add(id, formType, flags, replacement);
    if (displaced)
        arena_.destroy(displaced);
    return handle;
}

bool FormRegistry::destroy(FormHandle handle)
{
    FormBase* form = get(handle);
    if (!form)
        return false;

    form->set_form_id(0);              // SetFormID(0): the form is no longer reachable by id
    if (!store_.remove(handle))
        return false;
    return arena_.destroy(form);       // deleting destructor, then Deallocate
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
