# Example automation: opens a page and prints its title. Copy scripts into the "scripts" folder shown in Automate.
from sps import Browser
b = Browser()
b.goto("https://example.org")
print("Title:", b.title())
print("First 200 characters:", b.text()[:200])
