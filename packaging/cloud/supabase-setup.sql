-- FVD++ cloud projects: storage for a Supabase project.
-- Run once in the Supabase dashboard: SQL Editor > New query > paste > Run.
--
-- Creates the private bucket "projects". Each user's files live in a folder
-- named after their user id, and these policies only let a signed-in user
-- read, write and delete inside their own folder.

insert into storage.buckets (id, name, public, file_size_limit)
values ('projects', 'projects', false, 52428800)   -- 50 MB per project
on conflict (id) do nothing;

drop policy if exists "fvd: read own projects" on storage.objects;
drop policy if exists "fvd: add own projects" on storage.objects;
drop policy if exists "fvd: update own projects" on storage.objects;
drop policy if exists "fvd: delete own projects" on storage.objects;

create policy "fvd: read own projects" on storage.objects
    for select to authenticated
    using (bucket_id = 'projects' and (storage.foldername(name))[1] = auth.uid()::text);

create policy "fvd: add own projects" on storage.objects
    for insert to authenticated
    with check (bucket_id = 'projects' and (storage.foldername(name))[1] = auth.uid()::text);

create policy "fvd: update own projects" on storage.objects
    for update to authenticated
    using (bucket_id = 'projects' and (storage.foldername(name))[1] = auth.uid()::text)
    with check (bucket_id = 'projects' and (storage.foldername(name))[1] = auth.uid()::text);

create policy "fvd: delete own projects" on storage.objects
    for delete to authenticated
    using (bucket_id = 'projects' and (storage.foldername(name))[1] = auth.uid()::text);
