> DISCLAIMER: Men at work. The code is absolute mess, the article is full of typos and may contain incorrect information.

# Docker under the hood

Docker is almost 14 years old. It's long past hype stage of the adoption cycle. It's just a one of many tools you reach daily.


Every tutorial says it's not a virtual machine but at the same time it has all the attributes of one: isolated environment and networking.

So what is it really? After 10 years of using Docker I finally decided to pop the hood and see what's there.
Thanks to [CodeCrafters](https://codecrafters.io) it was a pretty easy to keep the course.

This article is for people not familiar with Linux nuts and bolts.
For Windows veterans like me, for programmers busy doing applications but interested in how their workhorses doing the job.
If you are Linux pro - please help me improve this article and accompanying code.

Also, Docker is not a single technology. It's a big product.
So to be precise - we are building a small runtime to launch applications with isolated filesystem and processes namespace.
Networking, "copy-on-write" file system, Docker Hub internals and many other things are not covered for brevity.

# AI usage
My rule here is: embrace struggle where it improves me, skip it where I risk doing something unnecessary.

If you decide to build your own Docker yourself I highly recommend using AI only as a search or a "mentor".
You can simply copy [CLAUDE.md](CLAUDE.md) and make sure your AI do not give you shortcuts.
In "mentor mode" AI can:
- give you references to legendary StackOverflow questions and LWN articles
- explain unclear parts of man pages
- help you when you are stuck. For example, I got stuck with Ubuntu's default `kernel.apparmor_restrict_unprivileged_userns=1`.
  Without AI I'd need to go of course and traverse half of the Internet to understand what's going on. With AI I was able to solve it in 15 minutes.

However, I don't recommend using AI to check if your program is correct or doing coding for you.
The main point here is struggling with right things:
- building code that touches OS calls
- making bugs
- stepping through a debugger hundreds of times
- inspecting memory and variables

# A bit of history

Docker is a byproduct of another business - dotCloud Inc. Folks who built it aimed at a different thing - something similar to Heroku.
But they found demand in a containerization technology they built dotCloud upon. Thats when Docker Inc.was incorporated and team moved to Bay Area.

One thing to note - Docker is built on pillars that were already present in Linux kernel.
Some of the of them - for decades.

Also, Docker is not one of a kind. Just take a look at [OS-level virtualization
wiki](https://en.wikipedia.org/wiki/OS-level_virtualization) and sort by start of development.
You'll find `chroot` (1982), FreeBSD jail (200), LXC (2008) - those are just ones I heard about.

But what made Docker unique and led it to become a de facto standard technology?
In my humble opinion it's Dockerfile, Docker Hub, and community.

1. Dockerfile is like a common protocol everyone can use and build images in a repeatable way.
2. Docker Hub is a way to share those images just like a on Instagram (emm... like Binary Instagram).
3. Strong community is something that no good technology can survive without.

Think about open-source software. It became a thing in the 1980s but really took off with GitHub.
Same thing with Docker - it was possible to isolate applications before Docker, but Docker made it easy and built a community around it.

Let's grab our tools and start building our Docker. With ~~blackjack~~, and ... My apologies. I forgot to behave. Will not slip again.

# Step 1. Set up your tool belt

Here I'll use C without `++`s. We are going to touch Linux primitives. And the best way to do it is without any frameworks in the way. After all we don't want to learn another framework - we better understand the basics, then any framework you'll see will be an easy thing to crack.

Of course C has some costs. Memory management is not free, there are "landmines" everywhere - write past an array and no one will tell you up until you spent 2 hours figuring out why something on the stack has a weird value. But do not let C scare you - it's not that bad. As for pointers - just accept the reality that you have access to any piece of memory as if it is an array. And pointer is simply an index of that array. I promise you'll get over it.

Couple of the things I'll use here - `libcurl` and `cJSON`. `libcurl` is an engine of `curl`. We'll use it to talk to DockerHub servers via HTTPS. And `cJSON` to parse that pesky `JSON`.
I break my own rule of "no frameworks" on purpose. Maneuver to build HTTP client and JSON parser may cost us four weeks on C planet. And I like breaking the rules. Feels like I'm a little punk.

First let's learn something about UNIX-like systems.

## Syscalls

If you spent your life on Windows, or only programmed under frameworks like Spring Boot, FastAPI or Laravel and never touched Linux we need to set the ground (BTW that's my description - so don't take it as an offense).

Since we decided to speak to the OS directly we need to know the way. And the way to do it is called a syscall (a system call). In Windows there is Win32/64 calls - in UNIX they are syscalls.

Every time you open a file, socket or create a process under the hood you use syscalls.

Examples of syscalls we'll need here are `unshare`, `fork`, `chroot`, `chmod`, `open`. For you it will look like a function call.

To learn more you can type:
```bash
man 2 unshare
```

There you'll see a reason for choosing C - all the examples are in C. So you don't need to understand someone else's abstraction wrapping `unshare`, `open` and instead you're speaking the abstraction that the OS is providing. Kinda like a framework, but the lowest possible level for application developer.

### Fork ⑂

The famous UNIX way for parallelism. Debated, frowned upon, but still alive.

If you are like me - chances are you never touched this relic and only did threads, asyncs and spawn.

So how fork is different? - In short, it's a clone of the caller process. I feel your question here - "if it's a clone - why in the world do I need two identical processes running?".

When you call `fork` both processes continue from the same place in code. The parent process gets pid (process id) of a child and the child gets `0`.

![fork-debug.svg](assets/fork-debug.svg)

So when you fork, one process ends in one branch and another in `else`. I guess you can see how it can be used to do parallel work.

Wait for it. There is more weirdness incoming - `exec`.
### Exec
I warned you my friend. You can replace a current running process with another program. But why? This is a way to spin up another program! You fork it, the child branch replaces program and from there you are running a different process.

![fork-exec.svg](assets/fork-exec.svg)

### waitpid

Wait, wait, wait! In the parent we have to wait for the child to complete. I mean we don't have to, but it's useful to wait for the child to complete in some cases. For example, you want to run a program like `tar`, wait until it completes and move on. That's exactly what wait does. And of course it comes with some costs. The child can be killed, get paused or crash. And we should gracefully handle all those cases.

### More syscalls

We'll use even more syscalls - `open`, `chroot`, `chdir`, `unshare`. But those are not that weird and we will cover them along the way.

## Compiler, Debugger, IDE

Wild guess - you are already a seasoned programmer and you have opinions and your own tools. Go ahead and use them.

Here I used gcc, cmake and [JetBrains CLion](https://www.jetbrains.com/clion/) on Ubuntu (You'll not be able to build this code on MacOS - some syscalls are different)

![clion.png](assets/clion.png)

If you are a beginner, install Ubuntu and CLion. Both are free (clion is for non-commercial use).

One thing you might need to do is:

```bash
sudo sysctl -w kernel.apparmor_restrict_unprivileged_userns=0
```
This is something that will keep you sane while debugging your code.

## More tools

[guard.h](app/guard.h)
```c
// Poor man's error handling. Starting to miss exceptions already...
#define GUARD(cond) if(!(cond)) { goto cleanup; }
```

As you see my code is sprinkled with things like this:
```c
void do_something() {
    int op_result = -1;
    
    char* some_str = malloc(...); GUARD(some_str != NULL);
    
    op_result = some_io(...); GUARD(op_result != -1);


cleanup:
    if (some_str != NULL) {
        free(some_str);
        some_str = NULL;
    }
}
```
Those `GUARD`s are "poor man's error handling". 

If you professionally programmed C, I feel that you might hate me for this. For anyone who is going to write C - don't do this at work.

I have few excuses:
1. C is verbose. Proper error handling will discourage reading the code - it will be too verbose.
2. It's not production ready code.
3. I am missing exceptions or at least Rust's Result<> 

If your programming book told you avoid `goto` as a deadly sin - do not stop reading here. I'm not crazy. It's something that is OK in C. More on this: [Centralized exiting of functions](https://www.kernel.org/doc/html/latest/process/coding-style.html#centralized-exiting-of-functions) (Linux kernel coding style)

## Step 2. Spin a child process

Remember that docker is not a virtual machine?

When you run something like:
```bash
docker run alpine:latest /bin/echo hey
```

Docker spins up a process to run `/bin/echo` with an argument `hey` and monitors that process.

In my implementation the code is in [main.c](app/main.c)
Fork and wait portion is in `wait_fork` function and `exec` portion is in `isolate`.

For now, it's a bit too much of details. But in pseudocode it looks like this:

![fork-wait.svg](assets/fork-wait.svg)

# Step 3. Container

In Docker container looks like a separate OS. With its own filesystem. That's what `chroot` system call does. It's a system call that changes a root directory of a process to some other directory. It's useful for us because we can create a directory that will contain our process. And that's a container! In BSD it's called jail, but the goal is the same - isolate file system and make the process think that it has its own root directory. Of course the process should be inside of that directory.

![chroot-tree.svg](assets/chroot-tree.svg)

# Step 4. Process and user isolation

Now our process runs in its own container directory if it runs `ps` it will get a list of processes of the host. It will be able to send signals to those processes and be a guest with too many privileges. Let's make that guest obey our rules. And our rules are simple - you don't touch the surroundings and play inside your container.

Also, wouldn't it be cool if our process thinks it's running under superuser?

Both of these can be achieved with the `unshare(CLONE_NEWUSER | CLONE_NEWPID)` system call.

As you can see - by doing it you are saying goodbye to the user who started parent process. And asking OS to give you a new process space. Think about a teenager leaving for a big life. `unshare` is parent kissing goodbye, and `chdir+chroot` is a teenager actually hauling boxes out on their own.

From here your child process is on its own - they have their life: their own root directory (empty for now), their process space - whatever they start it will belong to them. But does it all come together into something like Docker? We can clone our process and replace it with some other code, duh!

# Make a coffee brake for an insight

I think this is a core insight that Docker team had. There are many different applications, websites, http services, ntp servers, only God knows what else people are running on the computers. Now each of them has their own dependencies. Some are statically compiled, some expect curl dynamic library in the path, not any curl but specific version and maybe built with libssl. If you are a .NET or Windows programmer you probably recognize this - it's something called [DLL Hell](https://en.wikipedia.org/wiki/DLL_hell). Here is the insight:

> what if instead of carefully managing all the dependencies we simply copy a whole OS user space (all the utilities, binaries, etc.)?

Why is it even possible? Isn't the OS a whole? Turns out with Linux it's not - there is a kernel, Linus' promise not to break userspace, and a userspace. Ubuntu has its own user space, Arch - its own, etc. So you can have one kernel but multiple different userspaces. Which means - one physical computer, with Linux but with multiple applications running under different user spaces and with different dependencies. All isolated of each other, thinking they are single tenants. No need to manage Virtual Machines. There is no VM overhead. Isn't it beautiful?

At the same time Docker team wasn't a single team who came to this insight. What they did is one more step forward - removal of friction. Most of these syscalls were available well before Docker arrived. But you had to be a nerd to be able to use them. In addition to runtime they invented a way to declaratively say what it is that you want to run on (the userspace), be it alpine, ubuntu or anything else. Build your own images and push and pull them just like git commits.

We effectively have a toy runtime to run applications, but we don't have the userspace to pull. Fortunately Docker Hub already exists and we can simply pull them. Let's do it!

# Step 5. Figure out HTTP and JSON
Before we start poking Docker Hub. We have to set the way to call it, read and parse the response.

It's not an easy thing to do in C. You have nothing for free here. As agreed I'll use libcurl to call endpoints and cJSON to parse the output. All the HTTP specific code is located in [http.h](app/http.h).

A common code using libcurl is pretty simple [original](https://curl.se/libcurl/c/CURLOPT_HTTPGET.html).
```c++
int main(void)
{
  CURL *curl = curl_easy_init();
  if(curl) {
    CURLcode result;
    curl_easy_setopt(curl, CURLOPT_URL, "https://example.com");
 
    /* use a GET to fetch this */
    curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
 
    /* Perform the request */
    result = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
  }
}
```

Of course sometimes we need to receive a body from a response into memory or file, read the response code, etc.

Each of those cases are covered in [http.h](app/http.h). If you're implementing it yourself - it's a lot of fun. This is literally first time I used linked list outside Leetcode. See [curl_slist_append](https://curl.se/libcurl/c/curl_slist_append.htm).
As for cJSON - you'll pick it up along the way.

# Step 6. Authentication dance

DockerHub allows anonymous access, but you still have to grab that bearer token. Let's do it really quick:

```bash
curl "https://auth.docker.io/token?service=registry.docker.io&scope=repository:library/busybox:pull"
```

You'll get something like this
```JSON
{
 "token":"eyJhb...",
 "access_token":"eyJhb...",
 "expires_in":300,
 "issued_at":"2026-11-29T13:40:58.253326839Z"
}
```

If you did any web development in the last 15 years - you know what to do. If you do not know - treat the value in `token` field as your ticket to do things. It expires after some time. So come back and get a new one if you see 401 for no good reason.

# Step 7. Manifests, manifest, image

You can't simply put the image on the Internet. Docker works on multiple architectures. So there must be a way to grab a different image for Intel and for Apple Silicon. So there must be some kind of manifest telling us where to find an image that fits our hardware.

Let's actually try to inspect an image manifest.

```bash
curl -H "Authorization: Bearer $TOKEN" -H "Accept: application/vnd.docker.distribution.manifest.v2+json" "https://registry.hub.docker.com/v2/library/busybox/manifests/latest" -o manifests.json
```

```json
{
 "manifests": [
  {
   "annotations": {
    "com.docker.official-images.bashbrew.arch": "amd64",
    "org.opencontainers.image.base.name": "scratch",
    "org.opencontainers.image.created": "2026-09-08T23:04:09Z",
    "org.opencontainers.image.revision": "066dbf90090ab2dbb905310fac2fa10ea39a7ba6",
    "org.opencontainers.image.source": "https://github.com/docker-library/busybox.git",
    "org.opencontainers.image.url": "https://hub.docker.com/_/busybox",
    "org.opencontainers.image.version": "1.38.0-glibc"
   },
   "digest": "sha256:f97baa533a26513c453a362be331a43eb60214302f449c16571b23cea141dce4",
   "mediaType": "application/vnd.oci.image.manifest.v1+json",
   "platform": {
    "architecture": "amd64",
    "os": "linux"
   },
   "size": 610
  },
  ...
 ],
 "mediaType": "application/vnd.oci.image.index.v1+json",
 "schemaVersion": 2
}
```
Hm, it's not a manifest. It's more of a manifest of manifests. Let's choose one of those array values and pay attention to `platform` and `digest`. Looks like there are a lot of different images, for multiple OSes and architectures. Let's pick one that works for us Linux+amd64. And try to fetch it from the same endpoint.

```bash
curl -L -H "Authorization: Bearer $TOKEN"  "https://registry.hub.docker.com/v2/library/busybox/blobs/$DIGEST"
```

This time there is something interesting - `layers`. It's only one of them. Let's try to grab it:

```curl -L -H "Authorization: Bearer $TOKEN"  "https://registry.hub.docker.com/v2/library/busybox/blobs/$BLOB_DIGEST" -o layer.tar

```

As you may see - it's a simple tar archive. Unpack it and you'll see something that looks like a userspace of a Linux distro:

```bash
cat blob.tar | tar -xz -C "root"
cd root
ls -la
```

TODO: show how it looks

If you ever touched a unix-like system you can easily recognize it - it's a set of user tools and utilities.

Here we are. We have an archive that contains all of the dependencies. All we need now is put it into our new container root, copy our program, fork and exec.

# Step 8. Talk to DockerHub from mydocker

Here I started to regret choosing C but it turned out to be not that bad. Code is a bit verbose, but all the heavy lifting is done by `libcurl` and `cJSON`.

There are no hidden currents - it's straight replication of what we've done manually on a previous step.

If you are really curious:
1. [http.h](app/http.h) - has basic abstraction to get the response in memory or in file
2. [hub.h](app/hub.h) - has all the DockerHub-specific parsing
3. [main.c](app/main.c) - shelling out to unpack tar

One thing worth attention is "shelling out". I use the same `fork+exec` mechanism to use external application `tar` to unpack layer. Isn't it cool?

# Step 9. Putting everything together

By now we have all the components:
1. Download image
2. Unpack it to a temp directory
3. unshare
4. Fork+exec

And that's exactly what you see in [main.c](app/main.c)

# Summary

We've taken a few tools, built a simple runtime that downloads a docker image, unpacks it and runs it in an isolated environment.

Of course Docker is much larger. Things that were deliberately skipped for brevity are pivot_root, networking, copy-on-write file system and many other things. What's next? I encourage you to lurk for more materials: