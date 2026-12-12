# Docker runtime under the hood

I have used Docker for the last 10 years.
It feels like magic. Faster than a Virtual Machine with all the attributes of one.
I knew it is not a VM, yet I carried a mental model: “it's a mini-VM.”

I watched multiple tutorials. All are good. But all give analogies.
"Think of your host as an apartment building. The kernel is the foundation and the shared plumbing of the building that every apartment uses." Wait, wait, wait, [Nana](https://youtu.be/0spp_CRM3tQ?t=180). I'm already overwhelmed. I need to understand what it is.

I rolled up my sleeves and tried to implement my [own Docker](https://app.codecrafters.io/courses/docker/overview).
I went out of my comfort zone. Told Claude to be my mentor. Took C, without a single plus.
After a warm and cozy .NET and Java, I was exposed to elements. Pointers, syscalls, stack and heap.
I felt every sharp corner through my bones. Stepped through the debugger a hundred times, wrote past an array and corrupted memory, and was stuck with AppArmor.
And I loved it!

I built a core part — a runtime. Just enough to grasp an idea without an extra abstraction.
Join me and I'll understand what Docker is.