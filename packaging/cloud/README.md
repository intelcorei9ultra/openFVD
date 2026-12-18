# Cloud projects server

FVD++ stores cloud projects in a [Supabase](https://supabase.com) project. It uses
Supabase Auth for accounts (email and password) and Supabase Storage for the
`.fvd` files. No server code runs besides Supabase itself. The free plan is
enough to get started.

## Set up

1. Create a project at supabase.com.
2. In **SQL Editor**, run [`supabase-setup.sql`](supabase-setup.sql). It creates the
   private `projects` bucket and the policies that keep each user in their own
   folder.
3. In **Authentication > Sign In / Providers > Email**, keep email sign-in on.
   With **Confirm email** on, new users must click the link in an email before
   they can sign in. For real use, set up your own SMTP server under
   **Authentication > Emails**, because the built-in sender is heavily rate-limited.
4. In **Project Settings > API**, copy the **Project URL** and the **anon public**
   key.
5. In FVD++, open **File > Cloud Projects...** and enter both. Each user then
   creates an account or signs in in the same window.

The anon key is meant to be public: it only allows what the policies in
`supabase-setup.sql` allow. Never put the `service_role` key into FVD++.

## How it works in FVD++

- **File > Cloud Projects...** (Ctrl+Shift+O) lists your projects, opens them and
  deletes them. It also saves the current project to the cloud.
- **File > Save to Cloud...** (Ctrl+Alt+S) uploads the current project under a name.
- An opened cloud project is kept as a local copy in
  `%LOCALAPPDATA%\FVD\cloud\<user id>\` (`~/.local/share/FVD/cloud/...` on
  Linux). **Save** (Ctrl+S) writes that copy and uploads it. If the upload
  fails, the copy is still saved, and the status bar says so.
- Server settings and the sign-in session (a refresh token, never the password)
  are kept in `cloud.ini` in the same folder. **Sign out** removes the session.
- Two computers saving the same project overwrite each other: the last save wins.
