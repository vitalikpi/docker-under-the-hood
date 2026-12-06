> DISCLAIMER: Men at work. The code is absolute mess, the article is full of typos and may contain incorrect information.

# Build your own Docker

Docker is almost 13 years. It no longer a hype tech. It became a boring tech you see daily.

As someone coming from Microsoft tech stack it was always a bit of magic to me. It's not a virtual machine but at the same time it has all the attributes of one: isolated environment and networking.

I used docker for almost a decade now. But almost never bothered popping up the hood and looking what's there. With CodeCrafters subscription though I had to. I could not stand a short challange that would teach me basics.

This article is my reflection on what doecker is, and what it is not. If you a Linux pro - you likely will not find anything new here. But If you a Windows veteran or a Linux novice you'll find a couple of ideas useful.

# A bit of history

Docker is a byproduct of another business - dotCloud Inc. Folks who built it aimed at different thing - something similar to Heroku. But they found demand in a containerization technology they built dotCloud upon. SO they spun up a Docker Inc. and moved to Bay Area. 

# Is docker one of a kind?
It is not. Docker is not of of it's kind. Just take a look at https://en.wikipedia.org/wiki/OS-level_virtualization and sort by start of development. You'll find `chroot`, FreeBSD jail, LXC - those are just ones I heard about. But what made Docker unique and lead it to become a defacto standard technology? It's community, and a simple idea of a Docker file a repeatable way of building an artifact and Docker Hub - a way to share your artifacts. Think about open-source software, it became a thing in 1980 but really took off with GitHub. Same thing with Docker - it was possible to isolate application before Docker, but docker made it easy and built a community around it.

# So is it a Virtual Machine?
It is not. It's simply your process running on a Linux machine, packed with dependencies into something called a image.

The process is isolated from the host OS and "thinks" it runs just as a usual process.

# What we do here?
To be precise - we are developing a toy runtime similar tp Docker's runtime. By no mean it can a be single thing to accomplish. But it's a core. 

Here I'll use `C` without `++`s. Why so? It's because we are going to touch Linux primitives. And the best way to do it is to do without any frameworks in the way. After all we don't want to learn another framework - we better understand the basics, then any framework you'll see will be an easy thing to crack.

# Tools

Of course `C` has some costs. Memory management is not free, there are "landmines" everywhere - write past an array and no one will tell you up until you spent 2 hours figuring out why something on the stack has a weird value. But do not let `C` scare you - it's not that bad. As for pointers - just accept the reality that you have access to any piece of memory as if it is an array. And pointer is simply a index of that array.  

Couple of the things I'll use here to avoid doing something unnecessary - `libcurl` and `cJSON`. `libcurl` is an engine of `curl` - to talk to DockerHub servers via HTTP. And `cJSON` to parse that pesky `JSON`.

... to be continued