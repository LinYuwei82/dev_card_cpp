export {};

declare global {
  interface Window {
    __devcardPrint?: {
      ready: () => string;
      done: () => string;
    };
  }
}
