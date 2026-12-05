import { mount } from 'svelte';
import App from './App.svelte';
import './app.css';
import './styles/print.css';

const target = document.getElementById('app');
if (!target) throw new Error('Missing #app root');

export default mount(App, { target });
